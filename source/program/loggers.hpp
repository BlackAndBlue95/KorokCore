#pragma once

#include <lib/log/logger_mgr.hpp>

// No loggers: exlaunch's startup log reads every loaded module's name, which not every loader provides.
inline exl::log::LoggerMgr<> Logging;
