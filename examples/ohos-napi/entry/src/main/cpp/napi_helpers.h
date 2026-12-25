#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include <napi/native_api.h>
#include <arkui/native_node.h>

namespace demo::napi {

bool ReadInt(napi_env env, napi_value value, int32_t& out);
bool ReadDouble(napi_env env, napi_value value, double& out);
bool ReadCallback(napi_env env, napi_value value, napi_value& out);
napi_value Int(napi_env env, int32_t value);
napi_value String(napi_env env, const std::string& value);
int32_t NodeContent(napi_env env, napi_value value, ArkUI_NodeContentHandle& out);
bool Args(napi_env env, napi_callback_info info, size_t count, napi_value* values);

}  // namespace demo::napi
