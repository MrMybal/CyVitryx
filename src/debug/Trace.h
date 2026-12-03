// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#pragma once

#ifndef CYVITRYX_TRACE_ENABLED
#define CYVITRYX_TRACE_ENABLED 0
#endif

#if CYVITRYX_TRACE_ENABLED
#include <CyInsightLib/Macros.hpp>
#if !CYINSIGHTLIB_ENABLED
#error "CyVitryx tracing requires an enabled, application-owned CyInsightLib runtime"
#endif
#define CYV_TRACE_SCOPE(name) CYI_SCOPE(name)
#define CYV_TRACE_COUNTER_DEFINE(id, name, unit) CYI_COUNTER_DEFINE(id, name, unit)
#define CYV_TRACE_COUNTER_ADD(id, value) CYI_COUNTER_ADD(id, value)
#define CYV_TRACE_COUNTER_SET(id, value) CYI_COUNTER_SET(id, value)
#define CYV_TRACE_LOG(level, category, message) CYI_LOG(level, category, message)
#else
// Deliberately omit the dependency and all argument evaluation in normal builds.
#define CYV_TRACE_SCOPE(...) ((void)0)
#define CYV_TRACE_COUNTER_DEFINE(...) static_assert(true, "")
#define CYV_TRACE_COUNTER_ADD(...) ((void)0)
#define CYV_TRACE_COUNTER_SET(...) ((void)0)
#define CYV_TRACE_LOG(...) ((void)0)
#endif
