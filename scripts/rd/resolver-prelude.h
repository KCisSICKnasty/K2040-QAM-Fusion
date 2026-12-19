#pragma once
#include <boost/stl_interfaces/iterator_interface.hpp>
#include <boost/stl_interfaces/sequence_container_interface.hpp>
#include <fmt/format.h>
#include <mmio/mmio.hpp>
#include <spdlog/spdlog.h>
#undef MEM_RELEASE
#undef PAGE_EXECUTE_READWRITE
#undef GetEnvironmentVariable
#undef CreateFileMapping
#undef CreateMutex
#undef GetFileVersionInfo
#undef GetFileVersionInfoSize
#undef GetModuleFileName
#undef GetModuleHandle
#undef MessageBox
#undef OutputDebugString
#undef VerQueryValue
#include <F4SE/F4SE.h>
#undef near
#undef far

#define PAGE_EXECUTE_READWRITE 0x40
#define MEM_RELEASE 0x8000
