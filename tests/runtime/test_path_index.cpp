// The index of the game's files (runtime/common/path_index.h).
#include "mini_test.h"
#include "path_index.h"
#include <fstream>
#include <unistd.h>
namespace fs = std::filesystem;

struct Tree {
    fs::path root = fs::canonical(fs::temp_directory_path()) / ("nfsmw_index_" + std::to_string(::getpid()));
    Tree() {
        fs::remove_all(root);
        for (const char* f : {"CARS/911Turbo/GEOMETRY.BIN", "CARS/911Turbo/Textures.bin", "TRACKS/STREAML2RA.BUN", "Documents/NFS/SAVE", "speed.exe"}) {
            fs::create_directories((root / f).parent_path());
            std::ofstream(root / f) << "x";
        }
        fs::create_symlink(root / "speed.exe", root / "LINK.EXE");
    }
    ~Tree() { std::error_code e; fs::remove_all(root, e); }
};

MINI_TEST(PathIndex, FindsEveryFileInAnyCase) {
    Tree t; PathIndex i;
    i.fill(t.root, "documents");
    EXPECT_TRUE(i.find("cars/911turbo/geometry.bin") == t.root / "CARS/911Turbo/GEOMETRY.BIN");
    EXPECT_TRUE(i.find("cars/911turbo/textures.bin") == t.root / "CARS/911Turbo/Textures.bin");
    EXPECT_TRUE(i.find("tracks") == t.root / "TRACKS");
    EXPECT_TRUE(i.find("speed.exe") == t.root / "speed.exe");
    EXPECT_EQ(i.size(), 7u);
}
MINI_TEST(PathIndex, LeavesOutTheSavesTheLinksAndWhatIsMissing) {
    Tree t; PathIndex i;
    i.fill(t.root, "documents");
    EXPECT_FALSE(i.find("documents").has_value());
    EXPECT_FALSE(i.find("documents/nfs/save").has_value());
    EXPECT_FALSE(i.find("link.exe").has_value());
    EXPECT_FALSE(i.find("cars/none").has_value());
}
MINI_TEST(PathIndex, DeletingForgetsThatPathOnly) {
    Tree t; PathIndex i;
    i.fill(t.root, "documents");
    i.add("cars2", t.root / "CARS2");
    i.forget(t.root / "CARS");
    EXPECT_FALSE(i.find("cars").has_value());
    EXPECT_FALSE(i.find("cars/911turbo/geometry.bin").has_value());
    EXPECT_TRUE(i.find("cars2").has_value());
    EXPECT_TRUE(i.find("tracks/streaml2ra.bun").has_value());
}
MINI_TEST(PathIndex, AMissingFolderIsAnEmptyIndex) {
    PathIndex i;
    i.fill("/no/such/folder", "documents");
    EXPECT_EQ(i.size(), 0u);
}
MINI_TEST_MAIN()
