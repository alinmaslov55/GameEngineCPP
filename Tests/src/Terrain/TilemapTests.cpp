#include <gtest/gtest.h>
#include "Engine/Terrain/Tilemap/Tilemap.h"
#include "Engine/Terrain/Tilemap/TileSet.h"

namespace {

TEST(TilemapTest, InitializationAndBounds) {
    Engine::Tilemap tilemap(10, 8);
    EXPECT_EQ(tilemap.GetWidth(), 10u);
    EXPECT_EQ(tilemap.GetHeight(), 8u);

    // Default tile has id 0 and is walkable
    const auto& defaultTile = tilemap.GetTile(0, 0);
    EXPECT_EQ(defaultTile.id, 0u);
    EXPECT_TRUE(defaultTile.walkable);
}

TEST(TilemapTest, SetAndGetTile) {
    Engine::Tilemap tilemap(4, 4);

    tilemap.SetTile(2, 3, 42, false);
    const auto& tile = tilemap.GetTile(2, 3);
    EXPECT_EQ(tile.id, 42u);
    EXPECT_FALSE(tile.walkable);

    // Out of bounds SetTile should not crash
    tilemap.SetTile(10, 10, 99, true);

    // Out of bounds GetTile should safely return invalid default tile without crashing
    const auto& oobTileSigned = tilemap.GetTile(static_cast<uint32_t>(-1), 500);
    EXPECT_EQ(oobTileSigned.id, 0u);
    EXPECT_FALSE(oobTileSigned.walkable);

    const auto& oobTileBoundary = tilemap.GetTile(4, 4);
    EXPECT_EQ(oobTileBoundary.id, 0u);
    EXPECT_FALSE(oobTileBoundary.walkable);
}

TEST(TileSetTest, AddAndRetrieveTiles) {
    Engine::TileSet tileSet;
    EXPECT_TRUE(tileSet.GetTiles().empty());

    // Looking up non-existent tile returns null
    EXPECT_EQ(tileSet.GetTileTexture(999), nullptr);

    // Add null texture or dummy pointer
    tileSet.AddTile(1, nullptr);
    EXPECT_EQ(tileSet.GetTiles().size(), 1u);
    EXPECT_EQ(tileSet.GetTileTexture(1), nullptr);
}

TEST(TileSetTest, DirectLookupAndOverflowFallback) {
    Engine::TileSet tileSet;
    auto dummyOwnerA = std::make_shared<int>(1);
    auto dummyOwnerB = std::make_shared<int>(2);
    auto texDirect = std::shared_ptr<Engine::SubTexture2D>(dummyOwnerA, reinterpret_cast<Engine::SubTexture2D*>(dummyOwnerA.get()));
    auto texOverflow = std::shared_ptr<Engine::SubTexture2D>(dummyOwnerB, reinterpret_cast<Engine::SubTexture2D*>(dummyOwnerB.get()));

    tileSet.AddTile(42, texDirect);
    tileSet.AddTile(5000, texOverflow);

    EXPECT_EQ(tileSet.GetTileTexture(42), texDirect);
    EXPECT_EQ(tileSet.GetTileTexture(5000), texOverflow);
    EXPECT_EQ(tileSet.GetTileTexture(41), nullptr);
    EXPECT_EQ(tileSet.GetTileTexture(5001), nullptr);
}

} // namespace

