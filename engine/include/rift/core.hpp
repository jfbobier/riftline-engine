// SPDX-License-Identifier: MIT
#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <stdexcept>
#include <memory>
#include <utility>

using Microsoft::WRL::ComPtr;
using std::vector;
using std::string;
using std::min;
using std::max;
using std::clamp;
namespace fs = std::filesystem;
inline std::ofstream trace;
inline fs::path root;
inline void check(HRESULT result, const char *operation) {
    if (FAILED(result)) {
        char code[40]; sprintf_s(code," (0x%08X)",unsigned(result));
        throw std::runtime_error(string(operation)+code);
    }
}
#define HR(op) check((op),#op)

#include "sdk/math.hpp"
using rift::sdk::pi;
using rift::sdk::V;
using rift::sdk::X;
using rift::sdk::Y;
using rift::sdk::Z;
using rift::sdk::dot;
using rift::sdk::cross;
using rift::sdk::length;
using rift::sdk::norm;
using rift::sdk::sat;
using rift::sdk::lerp;
using rift::sdk::rgb;
using rift::sdk::Frame;
using rift::sdk::facing;
using rift::sdk::Camera;
using rift::sdk::perspective;
using rift::sdk::Rng;
inline string two(int n){return (n<10?"0":string())+std::to_string(n);}
