#include <doctest.h>

#include <array>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "core/entity_layout.h"
#include "core/layouts.h"

using namespace counterstrikesharp::bindings;

namespace {

// An entity system in miniature, laid out as layout says: two identity chunks, one entity (at index) pointing at its
// identity, which points back at it.
struct FakeEntitySystem
{
    EntityLayout layout;
    std::vector<std::byte> chunk0, chunk1;
    std::array<const void*, 64> chunks{};
    std::array<std::byte, 0x40> entity{};
    const char* designerName = "weapon_ak47";

    FakeEntitySystem(const EntityLayout& layout, int index, std::uint32_t serial, std::uint32_t flags = 0)
        : layout(layout), chunk0(kIdentitiesPerChunk * layout.identitySize), chunk1(kIdentitiesPerChunk * layout.identitySize)
    {
        chunks[0] = chunk0.data();
        chunks[1] = chunk1.data();
        auto* identity = (index < kIdentitiesPerChunk ? chunk0.data() : chunk1.data()) + index % kIdentitiesPerChunk * layout.identitySize;
        const void* instance = entity.data();
        const std::uint32_t handle = serial << 15 | static_cast<std::uint32_t>(index);
        std::memcpy(identity, &instance, sizeof(instance));
        std::memcpy(identity + layout.handleOffset, &handle, sizeof(handle));
        std::memcpy(identity + layout.flagsOffset, &flags, sizeof(flags));
        std::memcpy(identity + layout.designerName, &designerName, sizeof(designerName));
        std::memcpy(entity.data() + layout.instanceIdentity, &identity, sizeof(identity));
    }

    void* ByIndex(int index, const EntityLayout& as) const { return EntityByIndex(chunks.data(), index, as); }
    void* ByHandle(std::uint32_t handle, const EntityLayout& as) const { return EntityByHandle(chunks.data(), handle, as); }
};

// Today's layout, and one where Valve grew the identity and moved every field.
constexpr EntityLayout kToday{ 0x70, 0x10, 0x10, 0x30, 0x20 };
constexpr EntityLayout kMoved{ 0x78, 0x18, 0x18, 0x38, 0x28 };

ResolutionReport ReportOf(const EntityLayout& layout, BindingStatus identitySizeStatus = BindingStatus::Resolved)
{
    const auto binding = [](std::string_view key, BindingKind kind, std::int64_t offset, BindingStatus status = BindingStatus::Resolved) {
        BindingResult result;
        result.key = std::string(key);
        result.kind = kind;
        result.status = status;
        result.offset = offset;
        if (status == BindingStatus::Failed) result.reason = FailureReason::LayoutMismatch;
        return result;
    };
    return ResolutionReport("b", { binding(layouts::EntityIdentitySize, BindingKind::Layout, layout.identitySize, identitySizeStatus),
                                   binding(layouts::EntityIdentityHandle, BindingKind::Layout, layout.handleOffset),
                                   binding(kInstanceIdentityKey, BindingKind::SchemaField, layout.instanceIdentity),
                                   binding(kIdentityFlagsKey, BindingKind::SchemaField, layout.flagsOffset),
                                   binding(kIdentityDesignerNameKey, BindingKind::SchemaField, layout.designerName) });
}

} // namespace

TEST_CASE("Entity lookups read the entity system through the layout they are given")
{
    for (const auto& layout : { kToday, kMoved })
    {
        CAPTURE(layout.identitySize);
        const FakeEntitySystem system(layout, 515, 7);
        const std::uint32_t handle = 7u << 15 | 515;

        CHECK(system.ByIndex(515, layout) == system.entity.data());
        CHECK(system.ByHandle(handle, layout) == system.entity.data());
        CHECK(HandleOfEntity(system.entity.data(), layout) == handle);
        CHECK(std::string(DesignerNameOfEntity(system.entity.data(), layout)) == "weapon_ak47");

        // No entity there, a stale serial, out of range: none.
        CHECK(system.ByIndex(514, layout) == nullptr);
        CHECK(system.ByIndex(1100, layout) == nullptr); // chunk 2 is not allocated
        CHECK(system.ByIndex(-1, layout) == nullptr);
        CHECK(system.ByIndex(kMaxEntities - 1, layout) == nullptr);
        CHECK(system.ByHandle(6u << 15 | 515, layout) == nullptr);
        CHECK(system.ByHandle(kInvalidEntityHandle, layout) == nullptr);
        CHECK(HandleOfEntity(nullptr, layout) == kInvalidEntityHandle);
        CHECK(DesignerNameOfEntity(nullptr, layout) == nullptr);
    }
}

TEST_CASE("Read through the wrong layout, entity lookups miss rather than return another entity")
{
    const FakeEntitySystem moved(kMoved, 515, 7);
    CHECK(moved.ByIndex(515, kToday) == nullptr);
    CHECK(moved.ByHandle(7u << 15 | 515, kToday) == nullptr);
}

TEST_CASE("An identity flagged EF_IS_INVALID_EHANDLE has its serial lowered, as GetRefEHandle does")
{
    const FakeEntitySystem system(kToday, 3, 7, 0x1);
    CHECK(HandleOfEntity(system.entity.data(), kToday) == (6u << 15 | 3));
    CHECK(system.ByHandle(6u << 15 | 3, kToday) == system.entity.data());
    CHECK(system.ByHandle(7u << 15 | 3, kToday) == nullptr);
}

TEST_CASE("A null designer name reads as empty, as CUtlSymbolLarge::String does")
{
    FakeEntitySystem system(kToday, 3, 7);
    const char* none = nullptr;
    auto* identity = system.chunk0.data() + 3 * kToday.identitySize;
    std::memcpy(identity + kToday.designerName, &none, sizeof(none));
    CHECK(std::string(DesignerNameOfEntity(system.entity.data(), kToday)).empty());
}

TEST_CASE("The entity layouts come from the report, and none while cssharp.entity/lookup is disabled")
{
    const auto layout = EntityLayoutOf(ReportOf(kMoved));
    REQUIRE(layout.has_value());
    CHECK(layout->identitySize == kMoved.identitySize);
    CHECK(layout->handleOffset == kMoved.handleOffset);
    CHECK(layout->instanceIdentity == kMoved.instanceIdentity);
    CHECK(layout->flagsOffset == kMoved.flagsOffset);
    CHECK(layout->designerName == kMoved.designerName);

    CHECK(EntityLayoutOf(ReportOf(kToday, BindingStatus::Pending)).has_value());
    CHECK_FALSE(EntityLayoutOf(ReportOf(kToday, BindingStatus::Failed)).has_value());
    CHECK_FALSE(EntityLayoutOf(ResolutionReport()).has_value());
}
