#include <doctest.h>

#include <cstdint>
#include <cstring>
#include <span>
#include <vector>

#include "core/binding_resolver.h"
#include "core/signature.h"

using namespace counterstrikesharp;

TEST_CASE("ParseSignature reads space-separated hex with ? wildcards")
{
    CHECK(ParseSignature("55 48 ? 89 E5") == std::vector<int16_t>{ 0x55, 0x48, -1, 0x89, 0xE5 });
    CHECK(ParseSignature("55 ?? e5") == std::vector<int16_t>{ 0x55, -1, 0xE5 });
}

TEST_CASE("ParseSignature reads code-style \\x hex with \\x2A wildcards")
{
    CHECK(ParseSignature(R"(\x55\x2A\xE5)") == std::vector<int16_t>{ 0x55, -1, 0xE5 });
}

TEST_CASE("ParseSignature rejects invalid patterns")
{
    CHECK(ParseSignature("").empty());
    CHECK(ParseSignature("55 GG E5").empty());
    CHECK(ParseSignature("55 4 E5").empty());
    CHECK(ParseSignature("55 488 E5").empty());
    CHECK(ParseSignature(R"(\x55\xZZ)").empty());
}

TEST_CASE("FindPattern finds a match at the final candidate position")
{
    const std::vector<std::uint8_t> bytes{ 0x00, 0x11, 0x22, 0x33 };
    const auto* match = FindPattern(bytes.data(), bytes.size(), ParseSignature("22 33"));
    REQUIRE(match != nullptr);
    CHECK(match - bytes.data() == 2);
}

TEST_CASE("FindPattern honours wildcards, including a leading one")
{
    const std::vector<std::uint8_t> bytes{ 0x10, 0xAA, 0x20, 0x30 };
    const auto* match = FindPattern(bytes.data(), bytes.size(), ParseSignature("? 20 30"));
    REQUIRE(match != nullptr);
    CHECK(match - bytes.data() == 1);
}

TEST_CASE("FindPattern returns nullptr when absent or when the range is shorter than the pattern")
{
    const std::vector<std::uint8_t> bytes{ 0x00, 0x11 };
    CHECK(FindPattern(bytes.data(), bytes.size(), ParseSignature("11 22")) == nullptr);
    CHECK(FindPattern(bytes.data(), bytes.size(), ParseSignature("00 11 22")) == nullptr);
    CHECK(FindPattern(bytes.data(), 0, ParseSignature("00")) == nullptr);
}

namespace {
std::vector<std::uint8_t> PseudoCode(std::size_t size)
{
    std::vector<std::uint8_t> bytes(size);
    std::uint32_t state = 12345;
    for (auto& byte : bytes)
    {
        state = state * 1103515245u + 12345u;
        byte = static_cast<std::uint8_t>(state >> 16);
    }
    return bytes;
}
} // namespace

TEST_CASE("SegmentCopyMatchesImage accepts an identical copy and one with a few hooked bytes")
{
    const auto live = PseudoCode(64 * 1024);
    auto disk = live;
    CHECK(SegmentCopyMatchesImage(disk.data(), live.data(), live.size()));

    for (std::size_t hook = 0; hook < 100; ++hook) // 100 five-byte detours
        for (std::size_t i = 0; i < 5; ++i)
            disk[hook * 600 + i] ^= 0xFF;
    CHECK(SegmentCopyMatchesImage(disk.data(), live.data(), live.size()));
}

TEST_CASE("SegmentCopyMatchesImage rejects a copy read from the wrong file offset")
{
    // libserver.so: the executable PT_LOAD has p_offset 0x9e40fc but p_vaddr 0x9e50fc. Reading the file at the
    // virtual address yields the image shifted by 0x1000 bytes, so signatures resolve 0x1000 away from the function.
    const auto file = PseudoCode(64 * 1024 + 0x1000);
    const std::uint8_t* live = file.data();
    const std::uint8_t* shifted = file.data() + 0x1000;
    CHECK_FALSE(SegmentCopyMatchesImage(shifted, live, 64 * 1024));
}

namespace {
template <typename T> void Put(std::vector<std::uint8_t>& file, std::size_t offset, T value)
{
    std::memcpy(file.data() + offset, &value, sizeof(T));
}

struct ElfLoad
{
    std::uint32_t type = 1; // PT_LOAD
    std::uint64_t offset, vaddr, filesz;
};

// An ELF64 file of fileSize pseudo-random bytes with the given program headers (at 0x40).
std::vector<std::uint8_t> SyntheticElf(std::size_t fileSize, const std::vector<ElfLoad>& segments)
{
    auto file = PseudoCode(fileSize);
    const std::uint8_t ident[] = { 0x7F, 'E', 'L', 'F', 2, 1 };
    std::memcpy(file.data(), ident, sizeof(ident));
    Put<std::uint64_t>(file, 0x20, 0x40);
    Put<std::uint16_t>(file, 0x36, 56);
    Put<std::uint16_t>(file, 0x38, static_cast<std::uint16_t>(segments.size()));
    for (std::size_t i = 0; i < segments.size(); ++i)
    {
        const auto header = 0x40 + i * 56;
        Put<std::uint32_t>(file, header, segments[i].type);
        Put<std::uint64_t>(file, header + 0x8, segments[i].offset);
        Put<std::uint64_t>(file, header + 0x10, segments[i].vaddr);
        Put<std::uint64_t>(file, header + 0x20, segments[i].filesz);
    }
    return file;
}

struct PeSection
{
    std::uint32_t virtualSize, virtualAddress, rawSize, rawPointer;
};

// A PE file of fileSize pseudo-random bytes with the given section headers (e_lfanew 0x80, 0xF0-byte optional header).
std::vector<std::uint8_t> SyntheticPe(std::size_t fileSize, const std::vector<PeSection>& sections)
{
    auto file = PseudoCode(fileSize);
    file[0] = 'M';
    file[1] = 'Z';
    Put<std::uint32_t>(file, 0x3C, 0x80);
    Put<std::uint32_t>(file, 0x80, 0x00004550);
    Put<std::uint16_t>(file, 0x80 + 4 + 2, static_cast<std::uint16_t>(sections.size()));
    Put<std::uint16_t>(file, 0x80 + 4 + 16, 0xF0);
    for (std::size_t i = 0; i < sections.size(); ++i)
    {
        const auto header = 0x80 + 24 + 0xF0 + i * 40;
        Put<std::uint32_t>(file, header + 8, sections[i].virtualSize);
        Put<std::uint32_t>(file, header + 12, sections[i].virtualAddress);
        Put<std::uint32_t>(file, header + 16, sections[i].rawSize);
        Put<std::uint32_t>(file, header + 20, sections[i].rawPointer);
    }
    return file;
}

// Shaped like libserver.so: the code segment's file offset is 0x1000 below its virtual address.
std::vector<std::uint8_t> ServerLikeElf()
{
    return SyntheticElf(0x6000, { { 1, 0, 0, 0x40FC }, { 6 /* PT_PHDR */, 0x5000, 0x5000, 0x100 }, { 1, 0x40FC, 0x50FC, 0x1F04 } });
}
} // namespace

TEST_CASE("FileOffsetOf maps a loaded range to its file offset by the ELF program headers")
{
    const auto file = ServerLikeElf();
    CHECK(FileOffsetOf(file, 0x50FC, 0x1F04) == 0x40FC);
    CHECK(FileOffsetOf(file, 0x6000, 0x10) == 0x40FC + (0x6000 - 0x50FC));
    CHECK(FileOffsetOf(file, 0x100, 0x10) == 0x100);
    // Not a PT_LOAD, though its range is in the file.
    CHECK_FALSE(FileOffsetOf(file, 0x5000, 0x10).has_value());
    // Crosses the segment's end, or lies between segments.
    CHECK_FALSE(FileOffsetOf(file, 0x50FC, 0x1F05).has_value());
    CHECK_FALSE(FileOffsetOf(file, 0x4F00, 0x10).has_value());
}

TEST_CASE("FileOffsetOf refuses ELF layouts that point past the file or are not 64-bit little-endian")
{
    // The segment's file-backed part runs past the end of the file.
    CHECK_FALSE(FileOffsetOf(SyntheticElf(0x2000, { { 1, 0x1000, 0x2000, 0x1800 } }), 0x2000, 0x1800).has_value());
    // Program headers past the end of the file.
    auto truncated = ServerLikeElf();
    truncated.resize(0x40 + 56);
    CHECK_FALSE(FileOffsetOf(truncated, 0x50FC, 0x10).has_value());
    auto elf32 = ServerLikeElf();
    elf32[4] = 1;
    CHECK_FALSE(FileOffsetOf(elf32, 0x50FC, 0x10).has_value());
    auto bigEndian = ServerLikeElf();
    bigEndian[5] = 2;
    CHECK_FALSE(FileOffsetOf(bigEndian, 0x50FC, 0x10).has_value());
}

TEST_CASE("FileOffsetOf maps a loaded range to its file offset by the PE section headers")
{
    // .text: raw data is file-aligned past VirtualSize; .rdata: VirtualSize 0 means SizeOfRawData.
    const auto file = SyntheticPe(0x2400, { { 0x1800, 0x1000, 0x1A00, 0x400 }, { 0, 0x3000, 0x400, 0x1E00 } });
    CHECK(FileOffsetOf(file, 0x1000, 0x1800) == 0x400);
    CHECK(FileOffsetOf(file, 0x1100, 4) == 0x500);
    CHECK(FileOffsetOf(file, 0x3010, 0x10) == 0x1E10);
    // Past VirtualSize (padding), past the section, or before the first one.
    CHECK_FALSE(FileOffsetOf(file, 0x1000, 0x1900).has_value());
    CHECK_FALSE(FileOffsetOf(file, 0x3000, 0x401).has_value());
    CHECK_FALSE(FileOffsetOf(file, 0x400, 0x10).has_value());
}

TEST_CASE("FileOffsetOf refuses PE layouts that point past the file, and files that are neither ELF nor PE")
{
    CHECK_FALSE(FileOffsetOf(SyntheticPe(0x1000, { { 0x800, 0x1000, 0x800, 0xC00 } }), 0x1000, 0x800).has_value());
    auto noSignature = SyntheticPe(0x2400, { { 0x1800, 0x1000, 0x1A00, 0x400 } });
    Put<std::uint32_t>(noSignature, 0x80, 0);
    CHECK_FALSE(FileOffsetOf(noSignature, 0x1000, 0x10).has_value());
    auto truncated = SyntheticPe(0x2400, { { 0x1800, 0x1000, 0x1A00, 0x400 } });
    truncated.resize(0x80 + 24 + 0xF0 + 20);
    CHECK_FALSE(FileOffsetOf(truncated, 0x1000, 0x10).has_value());
    CHECK_FALSE(FileOffsetOf(PseudoCode(0x1000), 0, 0x10).has_value());
    CHECK_FALSE(FileOffsetOf(std::span<const std::uint8_t>{}, 0, 0).has_value());
}

TEST_CASE("A signature on bytes detoured in memory but pristine on disk resolves from the file copy, to the live address")
{
    const auto file = ServerLikeElf();
    constexpr std::uintptr_t kCodeRva = 0x50FC;
    constexpr std::size_t kCodeSize = 0x1F04;
    constexpr std::size_t kFunction = 0x200; // into the code segment
    const std::uint8_t prologue[] = { 0x55, 0x48, 0x89, 0xE5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54 };
    auto pristine = file;
    std::memcpy(pristine.data() + 0x40FC + kFunction, prologue, sizeof(prologue));

    // Loaded as the dynamic loader maps it, then detoured in memory: a jmp over the first five bytes.
    std::vector<std::uint8_t> live(kCodeRva + kCodeSize);
    std::memcpy(live.data() + kCodeRva, pristine.data() + 0x40FC, kCodeSize);
    const std::uint8_t jmp[] = { 0xE9, 0x11, 0x22, 0x33, 0x44 };
    std::memcpy(live.data() + kCodeRva + kFunction, jmp, sizeof(jmp));
    const auto base = reinterpret_cast<std::uintptr_t>(live.data());
    const auto* liveCode = live.data() + kCodeRva;
    const auto signature = "55 48 89 E5 41 57 ? 56 41 55 41 54";

    bindings::ModuleImage liveImage;
    liveImage.segments = { { base + kCodeRva, liveCode, kCodeSize } };
    CHECK(bindings::ScanSignature(liveImage, signature).matchCount == 0);

    const auto* copy = PristineCopyOf(pristine, kCodeRva, liveCode, kCodeSize);
    REQUIRE(copy == pristine.data() + 0x40FC);
    bindings::ModuleImage pristineImage;
    pristineImage.segments = { { base + kCodeRva, copy, kCodeSize } };
    const auto scan = bindings::ScanSignature(pristineImage, signature);
    CHECK(scan.matchCount == 1);
    CHECK(scan.firstMatch == base + kCodeRva + kFunction);
}

TEST_CASE("PristineCopyOf refuses a file that is not the loaded build, or that does not hold the segment")
{
    const auto file = ServerLikeElf();
    std::vector<std::uint8_t> live(0x50FC + 0x1F04);
    std::memcpy(live.data() + 0x50FC, file.data() + 0x40FC, 0x1F04);
    CHECK(PristineCopyOf(file, 0x50FC, live.data() + 0x50FC, 0x1F04) == file.data() + 0x40FC);

    // Another build at the same path: same layout, different code.
    auto replaced = ServerLikeElf();
    std::memcpy(replaced.data() + 0x40FC, PseudoCode(0x2000).data() + 7, 0x1F04);
    CHECK(PristineCopyOf(replaced, 0x50FC, live.data() + 0x50FC, 0x1F04) == nullptr);
    CHECK(PristineCopyOf(file, 0x50FC, live.data() + 0x50FC, 0x2000) == nullptr);
}
