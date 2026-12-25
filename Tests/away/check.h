#pragma once

#include <cstdio>
#include <fstream>
#include <sstream>

inline int failures = 0;

#define CHECK(condition, ...) \
	do { \
		if (!(condition)) { failures++; std::printf("  FAIL %s:%d  %s  ", __FILE__, __LINE__, #condition); std::printf(__VA_ARGS__); std::printf("\n"); } \
	} while (false)

inline std::string readFile(const std::string& path)
{
	std::ifstream in(path);
	std::stringstream text;
	text << in.rdbuf();
	return text.str();
}
