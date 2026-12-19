#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>

#include <spdlog/sinks/basic_file_sink.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <mutex>
#include <unordered_set>
#include <cstring>
#include <cmath>
#include <iterator>
#include <optional>
#include <unordered_map>
#include <vector>
#include <string_view>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <string>

using namespace std::literals;
