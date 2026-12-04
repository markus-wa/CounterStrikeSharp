#include "core/memory_module.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string_view>

#include "core/globals.h"
#include "platform.h"

#if _WIN32
#include <Psapi.h>
#include <winternl.h>
#else
#include <dlfcn.h>
#include <elf.h>
#include <fcntl.h>
#include <libgen.h>
#include <link.h>
#include <locale>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#endif

#include "core/memory.h"
#include "core/signature.h"
#include "dbg.h"
#include "log.h"

namespace counterstrikesharp::modules {

void Initialize()
{
    if (!moduleList.empty()) return;

#ifdef _WIN32
    // walk through peb to get modules
    const auto pteb = reinterpret_cast<PTEB>(__readgsqword(reinterpret_cast<DWORD_PTR>(&static_cast<NT_TIB*>(nullptr)->Self)));
    const auto peb = pteb->ProcessEnvironmentBlock;

    for (auto entry = peb->Ldr->InMemoryOrderModuleList.Flink; entry != &peb->Ldr->InMemoryOrderModuleList; entry = entry->Flink)
    {
        const auto module_entry = CONTAINING_RECORD(entry, LDR_DATA_TABLE_ENTRY, InMemoryOrderLinks);

        std::wstring_view w_name = module_entry->FullDllName.Buffer;

        // a hack way to do so
        std::string name(w_name.begin(), w_name.end());

        std::replace(name.begin(), name.end(), '\\', '/');

        // check for extension first
        if (name.rfind(MODULE_EXT) != name.length() - strlen(MODULE_EXT)) continue;

        // no addons
        if (name.find(R"(csgo/addons/)") != std::string::npos) continue;

        // we need only modules from ROOTBIN and GAMEBIN
        bool isFromRootBin = name.find(ROOTBIN) != std::string::npos;
        bool isFromGameBin = name.find(GAMEBIN) != std::string::npos;
        if (!isFromGameBin && !isFromRootBin) continue;

        auto mod = std::make_unique<CModule>(name, reinterpret_cast<std::uintptr_t>(module_entry->DllBase));
        // it will delete itself after going out of scope
        if (!mod->IsInitialized()) continue;

        moduleList.emplace_back(std::move(mod));
    }
#else
    dl_iterate_phdr([](struct dl_phdr_info* info, size_t, void*) {
        std::string name = info->dlpi_name;

        if (name.rfind(MODULE_EXT) != name.length() - strlen(MODULE_EXT)) return 0;

        if (name.find("csgo/addons") != std::string::npos) return 0;

        bool isFromRootBin = name.find(ROOTBIN) != std::string::npos;
        bool isFromGameBin = name.find(GAMEBIN) != std::string::npos;
        if (!isFromGameBin && !isFromRootBin) return 0;

        auto mod = std::make_unique<CModule>(name, info);
        if (!mod->IsInitialized()) return 0;

        moduleList.emplace_back(std::move(mod));
        return 0;
    }, nullptr);
#endif
}

CModule* GetModuleByName(std::string name)
{
#ifdef _WIN32
    // or add this in GetGameDirectory()?
    std::replace(name.begin(), name.end(), '\\', '/');
#endif

    const auto it = std::find_if(moduleList.begin(), moduleList.end(), [&name](const std::unique_ptr<CModule>& i) {
        return !i->m_pszModule.empty() && name.size() >= i->m_pszModule.size() &&
               name.substr(name.size() - i->m_pszModule.size()) == i->m_pszModule;
    });

    if (it == moduleList.end())
    {
        CSSHARP_CORE_ERROR("Cannot find module {}", name);

        return nullptr;
    }

    return it->get();
}

#ifdef _WIN32
CModule::CModule(std::string_view path, std::uint64_t base)
{
    const auto dos_header = reinterpret_cast<PIMAGE_DOS_HEADER>(base);
    if (dos_header->e_magic != IMAGE_DOS_SIGNATURE)
    {
        return;
    }

    const auto nt_header = reinterpret_cast<PIMAGE_NT_HEADERS>(base + dos_header->e_lfanew);
    if (nt_header->Signature != IMAGE_NT_SIGNATURE)
    {
        return;
    }

    m_base = reinterpret_cast<std::uint8_t*>(base);
    m_pszModule = path.substr(path.find_last_of('/') + 1);
    m_pszPath = path;
    m_baseAddress = base;
    m_size = nt_header->OptionalHeader.SizeOfImage;

    auto section = IMAGE_FIRST_SECTION(nt_header);

    for (auto i = 0; i < nt_header->FileHeader.NumberOfSections; i++, section++)
    {
        const auto is_executable = (section->Characteristics & IMAGE_SCN_MEM_EXECUTE) != 0;
        const auto is_readable = (section->Characteristics & IMAGE_SCN_MEM_READ) != 0;

        if (is_executable && is_readable)
        {
            const auto start = this->m_baseAddress + section->VirtualAddress;
            const auto size = (std::min)(section->SizeOfRawData, section->Misc.VirtualSize);
            m_vecSegments.push_back({ start, reinterpret_cast<const std::uint8_t*>(start), size });
        }
    }

    // Load all sections for FindVirtualTable
    section = IMAGE_FIRST_SECTION(nt_header);
    for (auto i = 0; i < nt_header->FileHeader.NumberOfSections; i++, section++)
    {
        const auto is_readable = (section->Characteristics & IMAGE_SCN_MEM_READ) != 0;

        if (is_readable)
        {
            const auto start = this->m_baseAddress + section->VirtualAddress;
            const auto size = (std::min)(section->SizeOfRawData, section->Misc.VirtualSize);

            std::string section_name(reinterpret_cast<const char*>(section->Name),
                                     strnlen(reinterpret_cast<const char*>(section->Name), IMAGE_SIZEOF_SHORT_NAME));

            auto& sec = m_sections.emplace_back();
            sec.m_szName = section_name;
            sec.m_pBase = reinterpret_cast<void*>(start);
            sec.m_iSize = size;
        }
    }

    DumpSymbols();

    if (m_fnCreateInterface == nullptr) return;

    m_bInitialized = true;
}
#else
#ifdef __linux__
#include "tier0/memdbgon.h"
#endif

// Credits:
// https://github.com/alliedmodders/sourcemod/blob/master/core/logic/MemoryUtils.cpp#L502-L587
// https://github.com/komashchenko/DynLibUtils/blob/5eb95475170becfcc64fd5d32d14ec2b76dcb6d4/module_linux.cpp#L95
// https://github.com/Source2ZE/CS2Fixes/blob/e1a7aebee8b846b9c6be514dba890646b04a7792/src/utils/plat_unix.cpp#L53
int GetModuleInformation(void* hModule, std::vector<Section>& m_sections)
{
    link_map* lmap;
    if (dlinfo(hModule, RTLD_DI_LINKMAP, &lmap) != 0)
    {
        dlclose(hModule);
        return 1;
    }

    int fd = open(lmap->l_name, O_RDONLY);
    if (fd == -1)
    {
        dlclose(hModule);
        return 2;
    }

    struct stat st;
    if (fstat(fd, &st) == 0)
    {
        void* map = mmap(nullptr, st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
        if (map != MAP_FAILED)
        {
            ElfW(Ehdr)* ehdr = static_cast<ElfW(Ehdr)*>(map);
            ElfW(Shdr)* shdrs = reinterpret_cast<ElfW(Shdr)*>(reinterpret_cast<uintptr_t>(ehdr) + ehdr->e_shoff);
            const char* strTab = reinterpret_cast<const char*>(reinterpret_cast<uintptr_t>(ehdr) + shdrs[ehdr->e_shstrndx].sh_offset);

            for (auto i = 0; i < ehdr->e_shnum; ++i)
            {
                ElfW(Shdr)* shdr = reinterpret_cast<ElfW(Shdr)*>(reinterpret_cast<uintptr_t>(shdrs) + i * ehdr->e_shentsize);
                if (*(strTab + shdr->sh_name) == '\0') continue;

                Section section;
                section.m_szName = strTab + shdr->sh_name;
                section.m_pBase = reinterpret_cast<void*>(lmap->l_addr + shdr->sh_addr);
                section.m_iSize = shdr->sh_size;
                m_sections.push_back(section);
            }

            munmap(map, st.st_size);
        }
    }

    close(fd);

    return 0;
}

CModule::CModule(std::string_view path, dl_phdr_info* info)
{
    m_pszModule = path.substr(path.find_last_of('/') + 1);
    m_pszPath = path.data();
    m_baseAddress = info->dlpi_addr;

    // By the path dl_iterate_phdr reported: a module without a SONAME (e.g. a leftover libserver_valve.so) is not
    // found by its basename.
    auto module = dlopen(m_pszPath.c_str(), RTLD_NOW | RTLD_NOLOAD);
    if (module == nullptr)
    {
        CSSHARP_CORE_WARN("Skipping module {}: cannot reopen it ({})", m_pszPath, dlerror());
        return;
    }
    GetModuleInformation(module, m_sections);

    for (auto i = 0; i < info->dlpi_phnum; i++)
    {
        auto address = m_baseAddress + info->dlpi_phdr[i].p_paddr;
        auto type = info->dlpi_phdr[i].p_type;
        auto is_dynamic_section = type == PT_DYNAMIC;
        if (is_dynamic_section)
        {
            DumpSymbols(reinterpret_cast<ElfW(Dyn)*>(address));
            continue;
        }

        if (type != PT_LOAD) continue;

        auto flags = info->dlpi_phdr[i].p_flags;

        auto is_executable = (flags & PF_X) != 0;
        auto is_readable = (flags & PF_R) != 0;

        if (!is_executable || !is_readable) continue;

        m_vecSegments.push_back({ address, reinterpret_cast<const std::uint8_t*>(address), info->dlpi_phdr[i].p_filesz });
    }

    if (m_fnCreateInterface == nullptr) return;

    m_bInitialized = true;
}
#endif

#ifdef _WIN32
void CModule::DumpSymbols()
{
    const auto dos_header = reinterpret_cast<PIMAGE_DOS_HEADER>(m_baseAddress);

    const auto nt_header = reinterpret_cast<PIMAGE_NT_HEADERS>(reinterpret_cast<std::uint8_t*>(m_baseAddress) + dos_header->e_lfanew);

    const auto [export_address_rva, export_size] = nt_header->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
    if (export_size == 0 || export_address_rva == 0) return;

    auto export_directory = reinterpret_cast<IMAGE_EXPORT_DIRECTORY*>(m_baseAddress + export_address_rva);
    const auto names = reinterpret_cast<uint32_t*>(m_baseAddress + export_directory->AddressOfNames);
    const auto addresses = reinterpret_cast<uint32_t*>(m_baseAddress + export_directory->AddressOfFunctions);
    const auto ordinals = reinterpret_cast<std::uint16_t*>(m_baseAddress + export_directory->AddressOfNameOrdinals);

    for (auto i = 0ull; i < export_directory->NumberOfNames; i++)
    {
        const auto export_name = reinterpret_cast<const char*>(m_baseAddress + names[i]);
        const auto address = m_baseAddress + addresses[ordinals[i]];

        if (address >= reinterpret_cast<uintptr_t>(export_directory) &&
            address < reinterpret_cast<uintptr_t>(export_directory) + export_size)
            continue;

        if (std::string_view(export_name) == "CreateInterface")
        {
            m_fnCreateInterface = reinterpret_cast<fnCreateInterface>(address);
        }

        _symbols[export_name] = address;
    }
}
#else
void CModule::DumpSymbols(ElfW(Dyn) * dyn)
{
    // thanks to https://stackoverflow.com/a/57099317
    auto GetNumberOfSymbolsFromGnuHash = [](ElfW(Addr) gnuHashAddress) {
        // See https://flapenguin.me/2017/05/10/elf-lookup-dt-gnu-hash/ and
        // https://sourceware.org/ml/binutils/2006-10/msg00377.html
        struct Header
        {
            uint32_t nbuckets;
            uint32_t symoffset;
            uint32_t bloom_size;
            uint32_t bloom_shift;
        };

        auto header = (Header*)gnuHashAddress;
        const auto bucketsAddress = gnuHashAddress + sizeof(Header) + (sizeof(std::uintptr_t) * header->bloom_size);

        // Locate the chain that handles the largest index bucket.
        uint32_t lastSymbol = 0;
        auto bucketAddress = (uint32_t*)bucketsAddress;
        for (uint32_t i = 0; i < header->nbuckets; ++i)
        {
            uint32_t bucket = *bucketAddress;
            if (lastSymbol < bucket)
            {
                lastSymbol = bucket;
            }
            bucketAddress++;
        }

        if (lastSymbol < header->symoffset)
        {
            return header->symoffset;
        }

        // Walk the bucket's chain to add the chain length to the total.
        const auto chainBaseAddress = bucketsAddress + (sizeof(uint32_t) * header->nbuckets);
        for (;;)
        {
            auto chainEntry = (uint32_t*)(chainBaseAddress + (lastSymbol - header->symoffset) * sizeof(uint32_t));
            lastSymbol++;

            // If the low bit is set, this entry is the end of the chain.
            if (*chainEntry & 1)
            {
                break;
            }
        }

        return lastSymbol;
    };

    m_dynamicTables.base = m_baseAddress;
    for (auto* entry = dyn; entry->d_tag != DT_NULL; ++entry)
    {
        switch (entry->d_tag)
        {
            case DT_RELA:
                m_dynamicTables.rela = reinterpret_cast<const void*>(entry->d_un.d_ptr);
                break;
            case DT_RELASZ:
                m_dynamicTables.relaSize = entry->d_un.d_val;
                break;
            case DT_JMPREL:
                m_dynamicTables.jmprel = reinterpret_cast<const void*>(entry->d_un.d_ptr);
                break;
            case DT_PLTRELSZ:
                m_dynamicTables.jmprelSize = entry->d_un.d_val;
                break;
            case DT_SYMTAB:
                m_dynamicTables.symbols = reinterpret_cast<const void*>(entry->d_un.d_ptr);
                break;
            case DT_STRTAB:
                m_dynamicTables.strings = reinterpret_cast<const char*>(entry->d_un.d_ptr);
                break;
            default:
                break;
        }
    }

    ElfW(Sym) * symbols{};
    ElfW(Word) * hash_ptr{};

    char* string_table{};
    std::size_t symbol_count{};

    while (dyn->d_tag != DT_NULL)
    {
        if (dyn->d_tag == DT_HASH)
        {
            hash_ptr = reinterpret_cast<ElfW(Word)*>(dyn->d_un.d_ptr);
            symbol_count = hash_ptr[1];
        }
        else if (dyn->d_tag == DT_STRTAB)
        {
            string_table = reinterpret_cast<char*>(dyn->d_un.d_ptr);
        }
        else if (!symbol_count && dyn->d_tag == DT_GNU_HASH)
        {
            symbol_count = GetNumberOfSymbolsFromGnuHash(dyn->d_un.d_ptr);
        }
        else if (dyn->d_tag == DT_SYMTAB)
        {
            symbols = reinterpret_cast<ElfW(Sym)*>(dyn->d_un.d_ptr);
        }

        dyn++;
    }

    for (auto i = 0; i < symbol_count; i++)
    {
        if (!symbols[i].st_name)
        {
            continue;
        }

        if (symbols[i].st_other != 0)
        {
            continue;
        }

        auto address = symbols[i].st_value + m_baseAddress;
        std::string_view name = &string_table[symbols[i].st_name];

        if (name == "CreateInterface")
        {
            m_fnCreateInterface = reinterpret_cast<fnCreateInterface>(address);
        }

        _symbols.insert({ name.data(), address });
    }
}
#endif

MappedFile::MappedFile(const std::string& path)
{
#ifdef _WIN32
    const auto file = CreateFileA(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                  OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return;
    LARGE_INTEGER size{};
    if (GetFileSizeEx(file, &size) && size.QuadPart > 0)
    {
        if (const auto mapping = CreateFileMappingA(file, nullptr, PAGE_READONLY, 0, 0, nullptr))
        {
            // The view keeps the mapping alive.
            if (const auto* view = MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0))
                m_bytes = { static_cast<const std::uint8_t*>(view), static_cast<std::size_t>(size.QuadPart) };
            CloseHandle(mapping);
        }
    }
    CloseHandle(file);
#else
    const int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd == -1) return;
    struct stat st{};
    if (fstat(fd, &st) == 0 && st.st_size > 0)
    {
        if (auto* map = mmap(nullptr, static_cast<std::size_t>(st.st_size), PROT_READ, MAP_PRIVATE, fd, 0); map != MAP_FAILED)
            m_bytes = { static_cast<const std::uint8_t*>(map), static_cast<std::size_t>(st.st_size) };
    }
    close(fd);
#endif
}

MappedFile::~MappedFile()
{
    if (m_bytes.empty()) return;
#ifdef _WIN32
    UnmapViewOfFile(m_bytes.data());
#else
    munmap(const_cast<std::uint8_t*>(m_bytes.data()), m_bytes.size());
#endif
}

const std::vector<vtable::CodeSegment>& CModule::GetSegments()
{
    // Plugins may scan from any thread.
    std::call_once(m_fileMapped, [this] {
        m_file.emplace(m_pszPath);
        for (auto& segment : m_vecSegments)
        {
            if (const auto* copy = PristineCopyOf(m_file->Bytes(), segment.address - m_baseAddress, segment.data, segment.size))
            {
                segment.data = copy;
                continue;
            }
            // Never scan a misaligned copy: signatures would resolve to the wrong address.
            CSSHARP_CORE_ERROR("On-disk bytes for {} at {:#x} are missing or do not match the loaded image, scanning loaded bytes",
                               m_pszPath, segment.address);
        }
    });
    return m_vecSegments;
}

void* CModule::FindSignature(const char* signature)
{
    if (signature == nullptr || strlen(signature) == 0)
    {
        return nullptr;
    }

    // Reject invalid patterns before scanning, so they cannot match as garbage bytes.
    const auto pattern = ParseSignature(signature);
    if (pattern.empty()) [[unlikely]]
    {
        CSSHARP_CORE_ERROR("Cannot convert signature \"{}\" to bytes", signature);
        return nullptr;
    }

    for (const auto& segment : GetSegments())
    {
        if (const auto* match = FindPattern(segment.data, segment.size, pattern))
            return reinterpret_cast<void*>(segment.address + static_cast<std::uintptr_t>(match - segment.data));
    }
#ifdef _WIN32
    // As before, Windows also finds plugin signatures anywhere else in the loaded image (data sections, headers).
    if (const auto* match = FindPattern(static_cast<const std::uint8_t*>(m_base), m_size, pattern)) return const_cast<std::uint8_t*>(match);
#endif
    return nullptr;
}

void* CModule::FindInterface(std::string_view name)
{
    if (_interfaces.empty())
    {
        auto RelToAbs = [](std::uintptr_t address, int offset) {
            const auto displacement = *reinterpret_cast<int32_t*>(address + offset);
            return address + offset + displacement + sizeof(int32_t);
        };

        auto address = reinterpret_cast<std::uintptr_t>(m_fnCreateInterface);

#ifndef _WIN32
        // CreateInterface on linux starts with a jmp instruciton
        address = RelToAbs(address, 1);
        // skipping 16 bytes to mov rax, interfaceRegisterList
        address += 16;
#endif

        using InstantiateInterfaceFn_t = void* (*)();

        class CInterfaceRegister
        {
          public:
            InstantiateInterfaceFn_t fnCreate;
            const char* szName;
            CInterfaceRegister* pNext;
        };

        void* ret_interface{};

        const auto interface_reg = *reinterpret_cast<CInterfaceRegister**>(RelToAbs(address, 3));
        for (auto list = interface_reg; list != nullptr; list = list->pNext)
        {
            auto interface_addrss = list->fnCreate();
            if (const std::string_view interface_name = list->szName; interface_name == name) ret_interface = interface_addrss;

            _interfaces.insert({ list->szName, reinterpret_cast<uintptr_t>(interface_addrss) });
        }

        if (ret_interface == nullptr)
        {
            // Replace Error() from hl2sdk-cs2, it essentially calls Plat_ExitProcess
            CSSHARP_CORE_ERROR("Could not find interface {} in {}", name, m_pszModule);
            Plat_ExitProcess(1);
        }

        return ret_interface;
    }

    const auto it = _interfaces.find(name.data());

    if (it == _interfaces.end())
    {
        CSSHARP_CORE_ERROR("Could not find interface {} in {}", name, m_pszModule);
        Plat_ExitProcess(1);
    }

    return reinterpret_cast<void*>(it->second);
}

void* CModule::FindSymbol(const std::string& name)
{
    if (const auto it = _symbols.find(name); it != _symbols.end())
    {
        return reinterpret_cast<void*>(it->second);
    }

    CSSHARP_CORE_ERROR("Cannot find symbol {}", name);
    return nullptr;
}

#ifdef _WIN32
void* CModule::FindVirtualTable(const std::string& name)
{
    auto runTimeData = GetSection(".data");
    auto readOnlyData = GetSection(".rdata");

    if (!runTimeData || !readOnlyData)
    {
        Warning("Failed to find .data or .rdata section\n");
        return nullptr;
    }

    std::string decoratedTableName = ".?AV" + name + "@@";

    SignatureIterator sigIt(runTimeData->m_pBase, runTimeData->m_iSize, (const byte*)decoratedTableName.c_str(),
                            decoratedTableName.size() + 1);
    void* typeDescriptor = sigIt.FindNext(false);

    if (!typeDescriptor)
    {
        Warning("Failed to find type descriptor for %s\n", name.c_str());
        return nullptr;
    }

    typeDescriptor = (void*)((uintptr_t)typeDescriptor - 0x10);

    const uint32_t rttiTDRva = (uintptr_t)typeDescriptor - (uintptr_t)m_base;

    ConMsg("RTTI Type Descriptor RVA: 0x%p\n", rttiTDRva);

    SignatureIterator sigIt2(readOnlyData->m_pBase, readOnlyData->m_iSize, (const byte*)&rttiTDRva, sizeof(uint32_t));

    while (void* completeObjectLocator = sigIt2.FindNext(false))
    {
        auto completeObjectLocatorHeader = (uintptr_t)completeObjectLocator - 0xC;
        // check RTTI Complete Object Locator header, always 0x1
        if (*(int32_t*)(completeObjectLocatorHeader) != 1) continue;

        // check RTTI Complete Object Locator vtable offset
        if (*(int32_t*)((uintptr_t)completeObjectLocator - 0x8) != 0) continue;

        SignatureIterator sigIt3(readOnlyData->m_pBase, readOnlyData->m_iSize, (const byte*)&completeObjectLocatorHeader, sizeof(void*));
        void* vtable = sigIt3.FindNext(false);

        if (!vtable)
        {
            Warning("Failed to find vtable for %s\n", name.c_str());
            return nullptr;
        }

        return (void*)((uintptr_t)vtable + 0x8);
    }

    Warning("Failed to find RTTI Complete Object Locator for %s\n", name.c_str());
    return nullptr;
}

const elf::RelocatedWords& CModule::Relocations()
{
    if (!m_relocations) m_relocations.emplace();
    return *m_relocations;
}

rtti::VtableLookup CModule::LookupVirtualTable(const std::string& name)
{
    const auto address = reinterpret_cast<std::uintptr_t>(FindVirtualTable(name));
    return { address, address != 0 ? 1u : 0u };
}
#endif

#ifndef _WIN32
const elf::RelocatedWords& CModule::Relocations()
{
    if (!m_relocations)
        m_relocations.emplace(m_dynamicTables, [](std::string_view name) {
            return reinterpret_cast<std::uintptr_t>(dlsym(RTLD_DEFAULT, std::string(name).c_str()));
        });
    return *m_relocations;
}

rtti::VtableLookup CModule::LookupVirtualTable(const std::string& name)
{
    std::vector<rtti::MemoryRegion> names;
    std::vector<rtti::MemoryRegion> data;
    for (const auto& section : m_sections)
    {
        const rtti::MemoryRegion region{ static_cast<const std::uint8_t*>(section.m_pBase), section.m_iSize };
        if (section.m_szName == ".rodata") names.push_back(region);
        else if (section.m_szName == ".data.rel.ro" || section.m_szName == ".data.rel.ro.local")
            data.push_back(region);
    }

    if (names.empty() || data.empty())
    {
        Warning("Failed to find .rodata or .data.rel.ro section\n");
        return {};
    }

    return rtti::FindPrimaryVtable(name, names, data);
}

void* CModule::FindVirtualTable(const std::string& name)
{
    const auto lookup = LookupVirtualTable(name);
    if (lookup.Ambiguous())
    {
        Warning("Ambiguous vtable for %s: %zu primary vtables match\n", name.c_str(), lookup.matchCount);
        return nullptr;
    }
    if (!lookup.Found())
    {
        Warning("Failed to find vtable for %s\n", name.c_str());
        return nullptr;
    }
    return reinterpret_cast<void*>(lookup.address);
}
#endif

} // namespace counterstrikesharp::modules
