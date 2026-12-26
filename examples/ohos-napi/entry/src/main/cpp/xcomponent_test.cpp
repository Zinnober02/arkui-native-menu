#include "xcomponent_test.h"

#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <hilog/log.h>
#include <ace/xcomponent/native_interface_xcomponent.h>

#include "demo_common.h"

namespace demo {

namespace {

EGLDisplay g_display = EGL_NO_DISPLAY;
EGLSurface g_surface = EGL_NO_SURFACE;
EGLContext g_context = EGL_NO_CONTEXT;

void DrawFrame(int32_t width, int32_t height) {
  if (g_display == EGL_NO_DISPLAY || g_surface == EGL_NO_SURFACE) {
    return;
  }
  glViewport(0, 0, width, height);
  glClearColor(0.05F, 0.08F, 0.15F, 1.0F);
  glClear(GL_COLOR_BUFFER_BIT);
  const float colors[4][3] = {
      {0.94F, 0.33F, 0.31F}, {0.26F, 0.72F, 0.42F}, {0.26F, 0.65F, 0.96F}, {0.91F, 0.25F, 0.48F}};
  glEnable(GL_SCISSOR_TEST);
  for (int32_t i = 0; i < 4; ++i) {
    glScissor(width / 12 + i * (width / 5), height / 10, width / 6, height / 5);
    glClearColor(colors[i][0], colors[i][1], colors[i][2], 1.0F);
    glClear(GL_COLOR_BUFFER_BIT);
  }
  glDisable(GL_SCISSOR_TEST);
  eglSwapBuffers(g_display, g_surface);
}

void OnSurfaceCreated(OH_NativeXComponent* component, void* window) {
  uint64_t width = 0;
  uint64_t height = 0;
  OH_NativeXComponent_GetXComponentSize(component, window, &width, &height);
  g_display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
  if (g_display == EGL_NO_DISPLAY || eglInitialize(g_display, nullptr, nullptr) != EGL_TRUE) {
    OH_LOG_Print(LOG_APP, LOG_ERROR, kDomain, kTag, "eglInitialize failed");
    return;
  }
  const EGLint config_attrs[] = {EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT,
                                 EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_NONE};
  EGLConfig config = nullptr;
  EGLint count = 0;
  if (eglChooseConfig(g_display, config_attrs, &config, 1, &count) != EGL_TRUE || count == 0) {
    OH_LOG_Print(LOG_APP, LOG_ERROR, kDomain, kTag, "eglChooseConfig failed");
    return;
  }
  const EGLint context_attrs[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
  g_context = eglCreateContext(g_display, config, EGL_NO_CONTEXT, context_attrs);
  g_surface = eglCreateWindowSurface(g_display, config,
                                    reinterpret_cast<EGLNativeWindowType>(window), nullptr);
  if (g_context == EGL_NO_CONTEXT || g_surface == EGL_NO_SURFACE) {
    OH_LOG_Print(LOG_APP, LOG_ERROR, kDomain, kTag, "eglCreateContext/WindowSurface failed");
    return;
  }
  eglMakeCurrent(g_display, g_surface, g_surface, g_context);
  DrawFrame(static_cast<int32_t>(width), static_cast<int32_t>(height));
  OH_LOG_Print(LOG_APP, LOG_INFO, kDomain, kTag, "xcomponent surface %{public}llux%{public}llu drawn by EGL",
               width, height);
}

void OnSurfaceChanged(OH_NativeXComponent* component, void* window) {
  uint64_t width = 0;
  uint64_t height = 0;
  OH_NativeXComponent_GetXComponentSize(component, window, &width, &height);
  DrawFrame(static_cast<int32_t>(width), static_cast<int32_t>(height));
}

void OnSurfaceDestroyed(OH_NativeXComponent* component, void* window) {
  (void)component;
  (void)window;
  if (g_display != EGL_NO_DISPLAY) {
    eglMakeCurrent(g_display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    if (g_surface != EGL_NO_SURFACE) eglDestroySurface(g_display, g_surface);
    if (g_context != EGL_NO_CONTEXT) eglDestroyContext(g_display, g_context);
    eglTerminate(g_display);
  }
  g_display = EGL_NO_DISPLAY;
  g_surface = EGL_NO_SURFACE;
  g_context = EGL_NO_CONTEXT;
}

OH_NativeXComponent_Callback g_callback = {OnSurfaceCreated, OnSurfaceChanged, OnSurfaceDestroyed, nullptr};

}  // namespace

void BindXComponent(napi_env env, napi_value exports) {
  napi_value instance = nullptr;
  if (napi_get_named_property(env, exports, OH_NATIVE_XCOMPONENT_OBJ, &instance) != napi_ok) {
    return;
  }
  OH_NativeXComponent* native_xcomponent = nullptr;
  napi_unwrap(env, instance, reinterpret_cast<void**>(&native_xcomponent));
  if (native_xcomponent == nullptr) {
    return;
  }
  OH_NativeXComponent_RegisterCallback(native_xcomponent, &g_callback);
  OH_LOG_Print(LOG_APP, LOG_INFO, kDomain, kTag, "xcomponent callback registered");
}

}  // namespace demo
