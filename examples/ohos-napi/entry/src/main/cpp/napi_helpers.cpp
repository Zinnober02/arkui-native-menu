#include "napi_helpers.h"

#include <arkui/native_node_napi.h>

namespace demo::napi {

bool Args(napi_env env, napi_callback_info info, size_t count, napi_value* values) {
  size_t argc = count;
  return napi_get_cb_info(env, info, &argc, values, nullptr, nullptr) == napi_ok && argc >= count;
}

bool ReadInt(napi_env env, napi_value value, int32_t& out) {
  return napi_get_value_int32(env, value, &out) == napi_ok;
}

bool ReadDouble(napi_env env, napi_value value, double& out) {
  return napi_get_value_double(env, value, &out) == napi_ok;
}

bool ReadCallback(napi_env env, napi_value value, napi_value& out) {
  napi_valuetype type = napi_undefined;
  if (napi_typeof(env, value, &type) != napi_ok || type != napi_function) {
    return false;
  }
  out = value;
  return true;
}

napi_value Int(napi_env env, int32_t value) {
  napi_value result = nullptr;
  napi_create_int32(env, value, &result);
  return result;
}

napi_value String(napi_env env, const std::string& value) {
  napi_value result = nullptr;
  napi_create_string_utf8(env, value.c_str(), value.size(), &result);
  return result;
}

int32_t NodeContent(napi_env env, napi_value value, ArkUI_NodeContentHandle& out) {
  return OH_ArkUI_GetNodeContentFromNapiValue(env, value, &out);
}

}  // namespace demo::napi