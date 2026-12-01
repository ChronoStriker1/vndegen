#ifndef VNKK_EXE_OPTIONS_H
#define VNKK_EXE_OPTIONS_H

#include <cstdint>
#include <string>
#include <vector>

std::string VNKKExecutableOptions(const std::vector<uint8_t> &exe);

std::string VNKKExecutableOptions(const std::string &path);

#endif
