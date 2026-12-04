#include "core/signature.h"

#include <algorithm>
#include <cstring>
#include <string>

namespace counterstrikesharp {

std::vector<int16_t> ParseSignature(std::string_view src)
{
    if (src.empty())
    {
        return {};
    }

    auto hex_char_to_byte = [](char c) -> int16_t {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;

        return -1;
    };

    std::vector<int16_t> result{};

    const bool is_code_style = src[0] == '\\';

    const std::string_view pattern = is_code_style ? R"(\x)" : " ";
    const std::string_view wildcard = is_code_style ? "2A" : "?";

    std::string::size_type pos = 0;

    while (pos < src.size())
    {
        std::string::size_type found = src.find(pattern, pos);
        if (found == std::string::npos)
        {
            found = src.size();
        }
        std::string_view str = src.substr(pos, found - pos);
        pos = found + pattern.size();

        if (str.empty()) continue;

        std::string byte(str.data(), str.size());

        if (byte.substr(0, wildcard.size()) == wildcard)
        {
            result.emplace_back(-1);
            continue;
        }

        if (byte.size() != 2)
        {
            return {};
        }

        const auto high = hex_char_to_byte(byte[0]);
        const auto low = hex_char_to_byte(byte[1]);

        if (high < 0 || low < 0)
        {
            return {};
        }

        result.emplace_back((high << 4) | low);
    }

    return result;
}

const std::uint8_t* FindPattern(const std::uint8_t* data, std::size_t size, const std::vector<int16_t>& pattern)
{
    if (pattern.empty() || size < pattern.size()) return nullptr;

    const auto first_byte = pattern[0];
    const std::uint8_t* end = data + size - pattern.size() + 1; // one past the last candidate start

    for (const std::uint8_t* current = data; current < end; ++current)
    {
        if (first_byte != -1)
        {
            current = std::find(current, end, first_byte);
            if (current == end) break;
        }

        if (std::equal(pattern.begin() + 1, pattern.end(), current + 1, [](auto opt, auto byte) {
            return opt == -1 || opt == byte;
        }))
        {
            return current;
        }
    }

    return nullptr;
}

bool SegmentCopyMatchesImage(const std::uint8_t* copy, const std::uint8_t* image, std::size_t size)
{
    std::size_t differing = 0;
    for (std::size_t i = 0; i < size; ++i)
    {
        if (copy[i] != image[i]) ++differing;
    }
    return differing <= size / 64;
}

namespace {
template <typename T> std::optional<T> Read(std::span<const std::uint8_t> file, std::uint64_t offset)
{
    if (offset > file.size() || sizeof(T) > file.size() - offset) return std::nullopt;
    T value;
    std::memcpy(&value, file.data() + offset, sizeof(T));
    return value;
}

// The file offset of [rva, rva + size) if a segment or section loaded at start, with extent bytes from the file at
// fileOffset, holds it, and those bytes are in the file.
std::optional<std::size_t> OffsetIn(std::span<const std::uint8_t> file,
                                    std::uint64_t start,
                                    std::uint64_t extent,
                                    std::uint64_t fileOffset,
                                    std::uintptr_t rva,
                                    std::size_t size)
{
    if (rva < start || rva - start > extent || size > extent - (rva - start)) return std::nullopt;
    const auto within = rva - start;
    if (fileOffset > file.size() || within > file.size() - fileOffset || size > file.size() - fileOffset - within) return std::nullopt;
    return fileOffset + within;
}

std::optional<std::size_t> ElfFileOffsetOf(std::span<const std::uint8_t> file, std::uintptr_t rva, std::size_t size)
{
    constexpr std::uint8_t kClass64 = 2, kLittleEndian = 1;
    constexpr std::uint32_t kLoad = 1;
    if (file.size() < 6 || file[4] != kClass64 || file[5] != kLittleEndian) return std::nullopt;

    // Elf64_Ehdr: e_phoff at 0x20, e_phentsize at 0x36, e_phnum at 0x38.
    const auto phoff = Read<std::uint64_t>(file, 0x20);
    const auto phentsize = Read<std::uint16_t>(file, 0x36);
    const auto phnum = Read<std::uint16_t>(file, 0x38);
    if (!phoff || !phentsize || !phnum || *phoff > file.size()) return std::nullopt;

    for (std::uint64_t i = 0; i < *phnum; ++i)
    {
        // Elf64_Phdr: p_type at 0x0, p_offset at 0x8, p_vaddr at 0x10, p_filesz at 0x20.
        const auto header = *phoff + i * *phentsize;
        const auto type = Read<std::uint32_t>(file, header);
        const auto offset = Read<std::uint64_t>(file, header + 0x8);
        const auto vaddr = Read<std::uint64_t>(file, header + 0x10);
        const auto filesz = Read<std::uint64_t>(file, header + 0x20);
        if (!type || !offset || !vaddr || !filesz) return std::nullopt;
        if (*type != kLoad) continue;
        if (const auto found = OffsetIn(file, *vaddr, *filesz, *offset, rva, size)) return found;
    }
    return std::nullopt;
}

std::optional<std::size_t> PeFileOffsetOf(std::span<const std::uint8_t> file, std::uintptr_t rva, std::size_t size)
{
    constexpr std::uint32_t kPeSignature = 0x00004550; // "PE\0\0"
    // IMAGE_DOS_HEADER: e_lfanew at 0x3C. IMAGE_NT_HEADERS: signature, then IMAGE_FILE_HEADER (NumberOfSections at +2,
    // SizeOfOptionalHeader at +16), then the optional header, then the section table.
    const auto lfanew = Read<std::uint32_t>(file, 0x3C);
    if (!lfanew || Read<std::uint32_t>(file, *lfanew) != kPeSignature) return std::nullopt;
    const auto sectionCount = Read<std::uint16_t>(file, *lfanew + 4 + 2);
    const auto optionalHeaderSize = Read<std::uint16_t>(file, *lfanew + 4 + 16);
    if (!sectionCount || !optionalHeaderSize) return std::nullopt;

    const std::uint64_t sections = *lfanew + 4 + 20 + *optionalHeaderSize;
    for (std::uint64_t i = 0; i < *sectionCount; ++i)
    {
        // IMAGE_SECTION_HEADER (40 bytes): VirtualSize at 8, VirtualAddress at 12, SizeOfRawData at 16,
        // PointerToRawData at 20.
        const auto header = sections + i * 40;
        const auto virtualSize = Read<std::uint32_t>(file, header + 8);
        const auto virtualAddress = Read<std::uint32_t>(file, header + 12);
        const auto rawSize = Read<std::uint32_t>(file, header + 16);
        const auto rawPointer = Read<std::uint32_t>(file, header + 20);
        if (!virtualSize || !virtualAddress || !rawSize || !rawPointer) return std::nullopt;
        // The file holds SizeOfRawData bytes (file-aligned, may run past the section's end); a VirtualSize of 0 means
        // "SizeOfRawData".
        const std::uint64_t extent = *virtualSize == 0 ? *rawSize : (std::min)(*virtualSize, *rawSize);
        if (const auto found = OffsetIn(file, *virtualAddress, extent, *rawPointer, rva, size)) return found;
    }
    return std::nullopt;
}
} // namespace

std::optional<std::size_t> FileOffsetOf(std::span<const std::uint8_t> file, std::uintptr_t rva, std::size_t size)
{
    if (file.size() >= 4 && std::memcmp(file.data(),
                                        "\x7F"
                                        "ELF",
                                        4) == 0)
        return ElfFileOffsetOf(file, rva, size);
    if (file.size() >= 2 && std::memcmp(file.data(), "MZ", 2) == 0) return PeFileOffsetOf(file, rva, size);
    return std::nullopt;
}

const std::uint8_t* PristineCopyOf(std::span<const std::uint8_t> file, std::uintptr_t rva, const std::uint8_t* live, std::size_t size)
{
    const auto offset = FileOffsetOf(file, rva, size);
    if (!offset) return nullptr;
    const auto* copy = file.data() + *offset;
    return SegmentCopyMatchesImage(copy, live, size) ? copy : nullptr;
}

} // namespace counterstrikesharp
