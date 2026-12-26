#include <string>

#include <hilog/log.h>
#include <napi/native_api.h>

#include "demo_app.h"
#include "demo_common.h"
#include "napi_helpers.h"
#include "xcomponent_test.h"

namespace {

demo::DemoApp g_app;
napi_env g_env = nullptr;
napi_ref g_timing_listener = nullptr;

void CallTimingListener(int32_t mode, void* context) {
  (void)context;
  if (g_env == nullptr || g_timing_listener == nullptr) {
    return;
  }
  napi_value callback = nullptr;
  if (napi_get_reference_value(g_env, g_timing_listener, &callback) != napi_ok || callback == nullptr) {
    return;
  }
  napi_value global = nullptr;
  napi_value argument = nullptr;
  napi_value ignored = nullptr;
  napi_get_global(g_env, &global);
  napi_create_int32(g_env, mode, &argument);
  (void)napi_call_function(g_env, global, callback, 1, &argument, &ignored);
}

napi_value RunSelfDrawnDemo(napi_env env, napi_callback_info info) {
  napi_value values[1];
  if (!demo::napi::Args(env, info, 1, values)) {
    return demo::napi::Int(env, NATIVE_MENU_ERR_INVALID_ARGUMENT);
  }
  ArkUI_NodeContentHandle content = nullptr;
  const int32_t rc = demo::napi::NodeContent(env, values[0], content);
  if (rc != ARKUI_ERROR_CODE_NO_ERROR || content == nullptr) {
    return demo::napi::Int(env, rc);
  }
  return demo::napi::Int(env, g_app.StartPage(content));
}

napi_value SetPageSize(napi_env env, napi_callback_info info) {
  napi_value values[2];
  double width = 0.0;
  double height = 0.0;
  if (!demo::napi::Args(env, info, 2, values) || !demo::napi::ReadDouble(env, values[0], width) ||
      !demo::napi::ReadDouble(env, values[1], height)) {
    return demo::napi::Int(env, NATIVE_MENU_ERR_INVALID_ARGUMENT);
  }
  g_app.SetPageSize(static_cast<float>(width), static_cast<float>(height));
  return demo::napi::Int(env, NATIVE_MENU_OK);
}

napi_value SetVpPerPx(napi_env env, napi_callback_info info) {
  napi_value values[1];
  double value = 0.0;
  if (!demo::napi::Args(env, info, 1, values) || !demo::napi::ReadDouble(env, values[0], value)) {
    return demo::napi::Int(env, NATIVE_MENU_ERR_INVALID_ARGUMENT);
  }
  return demo::napi::Int(env, g_app.SetVpPerPx(value));
}

napi_value Probe(napi_env env, napi_callback_info info) {
  (void)info;
  return demo::napi::String(env, g_app.Probe());
}

napi_value RunSelfTest(napi_env env, napi_callback_info info) {
  napi_value values[1];
  int32_t step = 0;
  if (!demo::napi::Args(env, info, 1, values) || !demo::napi::ReadInt(env, values[0], step)) {
    return demo::napi::String(env, "missing arguments");
  }
  return demo::napi::String(env, g_app.RunSelfTest(step));
}

napi_value SelfTestSummary(napi_env env, napi_callback_info info) {
  (void)info;
  return demo::napi::String(env, g_app.SelfTestSummary());
}

napi_value RunStressTest(napi_env env, napi_callback_info info) {
  napi_value values[1];
  int32_t mode = 0;
  if (!demo::napi::Args(env, info, 1, values) || !demo::napi::ReadInt(env, values[0], mode)) {
    return demo::napi::String(env, "missing arguments");
  }
  return demo::napi::String(env, g_app.RunStress(mode));
}

napi_value RegisterTimingListener(napi_env env, napi_callback_info info) {
  napi_value values[1];
  napi_value callback = nullptr;
  if (!demo::napi::Args(env, info, 1, values) || !demo::napi::ReadCallback(env, values[0], callback)) {
    return demo::napi::Int(env, NATIVE_MENU_ERR_INVALID_ARGUMENT);
  }
  if (g_timing_listener != nullptr) {
    napi_delete_reference(env, g_timing_listener);
  }
  g_env = env;
  napi_create_reference(env, callback, 1, &g_timing_listener);
  g_app.SetTimingListener(CallTimingListener, nullptr);
  return demo::napi::Int(env, NATIVE_MENU_OK);
}

napi_value RunTimingStep(napi_env env, napi_callback_info info) {
  napi_value values[3];
  int32_t mode = 0;
  int32_t action = 0;
  int32_t delay_ms = 0;
  if (!demo::napi::Args(env, info, 3, values) || !demo::napi::ReadInt(env, values[0], mode) ||
      !demo::napi::ReadInt(env, values[1], action) || !demo::napi::ReadInt(env, values[2], delay_ms)) {
    return demo::napi::String(env, "missing arguments");
  }
  return demo::napi::String(env, g_app.RunTiming(mode, action, delay_ms));
}

napi_value ShowXComponentMenu(napi_env env, napi_callback_info info) {
  napi_value values[2];
  double x = 0.0;
  double y = 0.0;
  if (!demo::napi::Args(env, info, 2, values) || !demo::napi::ReadDouble(env, values[0], x) ||
      !demo::napi::ReadDouble(env, values[1], y)) {
    return demo::napi::Int(env, NATIVE_MENU_ERR_INVALID_ARGUMENT);
  }
  return demo::napi::Int(env, g_app.ShowMenuAtVp(static_cast<float>(x), static_cast<float>(y)));
}

napi_value Init(napi_env env, napi_value exports) {
  g_env = env;
  napi_property_descriptor desc[] = {
      {"runSelfDrawnDemo", nullptr, RunSelfDrawnDemo, nullptr, nullptr, nullptr, napi_default, nullptr},
      {"setPageSize", nullptr, SetPageSize, nullptr, nullptr, nullptr, napi_default, nullptr},
      {"setVpPerPx", nullptr, SetVpPerPx, nullptr, nullptr, nullptr, napi_default, nullptr},
      {"probe", nullptr, Probe, nullptr, nullptr, nullptr, napi_default, nullptr},
      {"runSelfTest", nullptr, RunSelfTest, nullptr, nullptr, nullptr, napi_default, nullptr},
      {"selfTestSummary", nullptr, SelfTestSummary, nullptr, nullptr, nullptr, napi_default, nullptr},
      {"runStressTest", nullptr, RunStressTest, nullptr, nullptr, nullptr, napi_default, nullptr},
      {"registerTimingListener", nullptr, RegisterTimingListener, nullptr, nullptr, nullptr, napi_default,
       nullptr},
      {"runTimingStep", nullptr, RunTimingStep, nullptr, nullptr, nullptr, napi_default, nullptr},
      {"showXComponentMenu", nullptr, ShowXComponentMenu, nullptr, nullptr, nullptr, napi_default, nullptr},
  };
  const napi_status status = napi_define_properties(env, exports, sizeof(desc) / sizeof(desc[0]), desc);
  if (status != napi_ok) {
    OH_LOG_Print(LOG_APP, LOG_ERROR, demo::kDomain, demo::kTag, "define_properties failed status=%{public}d",
                 static_cast<int32_t>(status));
  }
  demo::BindXComponent(env, exports);
  return exports;
}

}  // namespace

static napi_module g_menuModule = {
    1,
    0,
    nullptr,
    Init,
    "entry",
    nullptr,
    {0},
};

extern "C" __attribute__((constructor)) void RegisterMenuModule() {
  napi_module_register(&g_menuModule);
}
