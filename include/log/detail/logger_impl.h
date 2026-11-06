// Logger implementation part
// This file must be included from C++ part.
// The implementation lives in log/core/; this header keeps the old include path
// and the headers it used to bring in.

#ifndef LOGGER_IMPL_HEADER
#define LOGGER_IMPL_HEADER

#include <log/logger_config.h>
#include <log/logger_pdetect.h>
#include <log/logger_pdefs.h>
#include <log/logger_interfaces.h>
#include <log/logger_varargs.h>
#include <log/logger_verbose.h>
#include <log/logger_stream.h>
#include <log/logger_cfg.h>

#include <log/detail/logger_cfgfn.h>
#include <log/detail/logger_mt.h>
#include <log/detail/logger_utils.h>
#include <log/detail/logger_strutils.h>

#if LOG_USE_MODULEDEFINITION
#include <log/detail/logger_moddef.h>
#endif /*LOG_USE_MODULEDEFINITION*/

#include <log/core/logger.h>

#endif /*LOGGER_IMPL_HEADER*/
