#pragma once
#include <filesystem>

std::filesystem::path keeperExecutable();
bool installedHere();
// prepareUpgrade releases only the copy at the install destination. A return
// value of 10 tells setup that a resident copy may need restarting on failure.
int prepareUpgrade();
int closeInstalledKeeper();
int adoptPortableKeeper();
bool loginStartup();
bool setLoginStartup(bool enable);
std::filesystem::path updateCache();
bool cleanUpdateCache();
