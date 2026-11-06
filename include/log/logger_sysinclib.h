
#ifndef LOGGER_SYSTEM_INCLUDES_AND_LIBRARIES_HEADER
#define LOGGER_SYSTEM_INCLUDES_AND_LIBRARIES_HEADER

#include "logger_config.h"
#include "logger_pdetect.h"

#ifdef LOG_COMPILER_MSVC
#pragma warning(disable : 4996)
#endif  // LOG_COMPILER_MSVC

#include <string>
#include <sstream>
#include <ostream>
#include <fstream>
#include <iostream>
#include <map>
#include <vector>
#include <algorithm>
#include <iterator>
#include <cstdio>
#include <ctime>
#include <cinttypes>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <list>

#if LOG_RTTI_ENABLED
#include <typeinfo>
#endif  // LOG_RTTI_ENABLED

#if LOG_CHECKED
#include <assert.h>
#endif  // LOG_CHECKED

#include <log/platform/system_includes.h>

#endif /*LOGGER_SYSTEM_INCLUDES_AND_LIBRARIES_HEADER*/
