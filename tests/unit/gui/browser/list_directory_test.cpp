#include "gui/browser/list_directory.hpp"

#include <fstream>
#include <string>
#include <vector>

#include <gtest/gtest.h>

namespace daw::gui::browser {
namespace {

class ListDirectoryTest : public ::testing::Test {
protected:
    void SetUp() override {
        root_ = std::filesystem::temp_directory_path() / "daw2026_list_directory_test";
        std::filesystem::remove_all(root_);
        std::filesystem::create_directories(root_);
    }

    void TearDown() override { std::filesystem::remove_all(root_); }

    void touchFile(const std::string& name) {
        std::ofstream file(root_ / name);
        file << "x";
    }

    void makeDir(const std::string& name) { std::filesystem::create_directories(root_ / name); }

    std::filesystem::path root_;
};

TEST_F(ListDirectoryTest, NonExistentDirectoryReturnsEmpty) {
    const auto entries = listDirectory(root_ / "does_not_exist", {});
    EXPECT_TRUE(entries.empty());
}

TEST_F(ListDirectoryTest, ListsParentThenDirectoriesThenFilesAllSortedCaseInsensitively) {
    touchFile("b.wav");
    touchFile("a.wav");
    touchFile("c.txt");
    makeDir("zdir");
    makeDir("Adir");

    const std::vector<std::string> extensions{".wav"};
    const auto entries = listDirectory(root_, extensions);

    ASSERT_EQ(entries.size(), 5u);  // ".." + Adir + zdir + a.wav + b.wav (c.txt filtered out)
    EXPECT_EQ(entries[0].name, "..");
    EXPECT_TRUE(entries[0].isDirectory);
    EXPECT_EQ(entries[1].name, "Adir");
    EXPECT_TRUE(entries[1].isDirectory);
    EXPECT_EQ(entries[2].name, "zdir");
    EXPECT_TRUE(entries[2].isDirectory);
    EXPECT_EQ(entries[3].name, "a.wav");
    EXPECT_FALSE(entries[3].isDirectory);
    EXPECT_EQ(entries[4].name, "b.wav");
    EXPECT_FALSE(entries[4].isDirectory);
}

TEST_F(ListDirectoryTest, EmptyExtensionListKeepsEveryFile) {
    touchFile("a.wav");
    touchFile("b.txt");

    const auto entries = listDirectory(root_, {});
    // ".." + a.wav + b.txt
    ASSERT_EQ(entries.size(), 3u);
    EXPECT_EQ(entries[1].name, "a.wav");
    EXPECT_EQ(entries[2].name, "b.txt");
}

TEST_F(ListDirectoryTest, ExtensionMatchingIsCaseInsensitive) {
    touchFile("D.WAV");
    const std::vector<std::string> extensions{".wav"};

    const auto entries = listDirectory(root_, extensions);
    ASSERT_EQ(entries.size(), 2u);  // ".." + D.WAV
    EXPECT_EQ(entries[1].name, "D.WAV");
}

}  // namespace
}  // namespace daw::gui::browser
