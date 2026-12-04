#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace counterstrikesharp {

// Parses a signature into bytes, with -1 for a wildcard. Accepts space-separated hex ("55 48 ? E5", wildcard ? or ??)
// and code style ("\x55\x2A\xE5", wildcard \x2A). Returns an empty vector for an invalid pattern.
std::vector<int16_t> ParseSignature(std::string_view src);

// Returns the first position in [data, data + size) where the pattern matches, or nullptr.
// Every candidate start is tested, including the last one (data + size - pattern size).
const std::uint8_t* FindPattern(const std::uint8_t* data, std::size_t size, const std::vector<int16_t>& pattern);

// True if a segment's on-disk copy is the loaded image's segment: at most 1 in 64 bytes differ (hooks and patches by
// other plugins). A copy read from the wrong file offset differs almost everywhere.
bool SegmentCopyMatchesImage(const std::uint8_t* copy, const std::uint8_t* image, std::size_t size);

// File offset of a module's loaded range [rva, rva + size) in the module file, by the file's own layout: ELF64 program
// headers (PT_LOAD, file-backed part) or PE32+ section headers (raw data). nullopt if the file is neither, its headers
// run past its end, or no single segment or section holds the range within the file.
std::optional<std::size_t> FileOffsetOf(std::span<const std::uint8_t> file, std::uintptr_t rva, std::size_t size);

// The module file's own copy of a loaded code segment (rva, size bytes, loaded at live): pristine bytes, which inline
// detours in memory (by any hook library, Metamod plugin or anti-cheat) never touch. A match at copy + n is at live + n.
// nullptr if the file does not hold the range, or its copy does not match the loaded segment (SegmentCopyMatchesImage:
// another build, e.g. the file was replaced since it was loaded).
const std::uint8_t* PristineCopyOf(std::span<const std::uint8_t> file, std::uintptr_t rva, const std::uint8_t* live, std::size_t size);

} // namespace counterstrikesharp
