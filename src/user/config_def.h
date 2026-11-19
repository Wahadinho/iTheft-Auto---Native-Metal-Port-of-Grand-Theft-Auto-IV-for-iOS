// This file gets included in both config.h and config.cpp, with their own macros changing
// the preprocessed output. The header is only going to have the declarations this way.

CONFIG_DEFINE_ENUM_LOCALISED("System", ELanguage, Language, ELanguage::English, true);
CONFIG_DEFINE("System", bool, ShowConsole, false, false);

CONFIG_DEFINE_LOCALISED("Input", bool, AllowBackgroundInput, false, false);

CONFIG_DEFINE_ENUM("Bindings", SDL_Scancode, Key_A, SDL_SCANCODE_S, false);
CONFIG_DEFINE_ENUM("Bindings", SDL_Scancode, Key_B, SDL_SCANCODE_D, false);
CONFIG_DEFINE_ENUM("Bindings", SDL_Scancode, Key_X, SDL_SCANCODE_A, false);
CONFIG_DEFINE_ENUM("Bindings", SDL_Scancode, Key_Y, SDL_SCANCODE_W, false);
CONFIG_DEFINE_ENUM("Bindings", SDL_Scancode, Key_DPadUp, SDL_SCANCODE_UNKNOWN, false);
CONFIG_DEFINE_ENUM("Bindings", SDL_Scancode, Key_DPadDown, SDL_SCANCODE_UNKNOWN, false);
CONFIG_DEFINE_ENUM("Bindings", SDL_Scancode, Key_DPadLeft, SDL_SCANCODE_Q, false);
CONFIG_DEFINE_ENUM("Bindings", SDL_Scancode, Key_DPadRight, SDL_SCANCODE_E, false);
CONFIG_DEFINE_ENUM("Bindings", SDL_Scancode, Key_Start, SDL_SCANCODE_RETURN, false);
CONFIG_DEFINE_ENUM("Bindings", SDL_Scancode, Key_Back, SDL_SCANCODE_BACKSPACE, false);
CONFIG_DEFINE_ENUM("Bindings", SDL_Scancode, Key_LeftTrigger, SDL_SCANCODE_1, false);
CONFIG_DEFINE_ENUM("Bindings", SDL_Scancode, Key_RightTrigger, SDL_SCANCODE_3, false);
CONFIG_DEFINE_ENUM("Bindings", SDL_Scancode, Key_LeftBumper, SDL_SCANCODE_UNKNOWN, false);
CONFIG_DEFINE_ENUM("Bindings", SDL_Scancode, Key_RightBumper, SDL_SCANCODE_UNKNOWN, false);
CONFIG_DEFINE_ENUM("Bindings", SDL_Scancode, Key_LeftStickUp, SDL_SCANCODE_UP, false);
CONFIG_DEFINE_ENUM("Bindings", SDL_Scancode, Key_LeftStickDown, SDL_SCANCODE_DOWN, false);
CONFIG_DEFINE_ENUM("Bindings", SDL_Scancode, Key_LeftStickLeft, SDL_SCANCODE_LEFT, false);
CONFIG_DEFINE_ENUM("Bindings", SDL_Scancode, Key_LeftStickRight, SDL_SCANCODE_RIGHT, false);
CONFIG_DEFINE_ENUM("Bindings", SDL_Scancode, Key_RightStickUp, SDL_SCANCODE_UNKNOWN, false);
CONFIG_DEFINE_ENUM("Bindings", SDL_Scancode, Key_RightStickDown, SDL_SCANCODE_UNKNOWN, false);
CONFIG_DEFINE_ENUM("Bindings", SDL_Scancode, Key_RightStickLeft, SDL_SCANCODE_UNKNOWN, false);
CONFIG_DEFINE_ENUM("Bindings", SDL_Scancode, Key_RightStickRight, SDL_SCANCODE_UNKNOWN, false);

CONFIG_DEFINE_LOCALISED("Audio", float, MasterVolume, 1.0f, false);
CONFIG_DEFINE_LOCALISED("Audio", float, MusicVolume, 0.6f, false);
CONFIG_DEFINE_LOCALISED("Audio", float, EffectsVolume, 0.6f, false);
CONFIG_DEFINE_ENUM_LOCALISED("Audio", EChannelConfiguration, ChannelConfiguration, EChannelConfiguration::Stereo, true);
CONFIG_DEFINE_LOCALISED("Audio", bool, MuteOnFocusLost, true, false);
CONFIG_DEFINE_LOCALISED("Audio", bool, MusicAttenuation, false, false);

CONFIG_DEFINE("Video", std::string, GraphicsDevice, "", true);
CONFIG_DEFINE_ENUM("Video", EGraphicsAPI, GraphicsAPI, EGraphicsAPI::Auto, true);
CONFIG_DEFINE("Video", int32_t, WindowX, WINDOWPOS_CENTRED, false);
CONFIG_DEFINE("Video", int32_t, WindowY, WINDOWPOS_CENTRED, false);
CONFIG_DEFINE_LOCALISED("Video", int32_t, WindowSize, -1, false);
CONFIG_DEFINE("Video", int32_t, WindowWidth, 1280, false);
CONFIG_DEFINE("Video", int32_t, WindowHeight, 720, false);
CONFIG_DEFINE_ENUM("Video", EWindowState, WindowState, EWindowState::Normal, false);
CONFIG_DEFINE_LOCALISED("Video", int32_t, Monitor, 0, false);
CONFIG_DEFINE_ENUM_LOCALISED("Video", EAspectRatio, AspectRatio, EAspectRatio::Fit, false);
// Smooth (bilinear) scaling of the presented image when it is resized; false: sharp nearest texels.
CONFIG_DEFINE("Video", bool, SmoothScaling, true, false);
CONFIG_DEFINE_LOCALISED("Video", float, ResolutionScale, 1.0f, false);
CONFIG_DEFINE_LOCALISED("Video", bool, Fullscreen, true, false);
CONFIG_DEFINE_LOCALISED("Video", bool, VSync, true, false);
CONFIG_DEFINE_ENUM("Video", ETripleBuffering, TripleBuffering, ETripleBuffering::Auto, false);
CONFIG_DEFINE_LOCALISED("Video", int32_t, FPS, 60, false);
CONFIG_DEFINE("Video", bool, ShowFPS, false, false);
CONFIG_DEFINE("Video", uint32_t, MaxFrameLatency, 2, false);
CONFIG_DEFINE_LOCALISED("Video", float, Brightness, 0.5f, false);
CONFIG_DEFINE_ENUM_LOCALISED("Video", EAntiAliasing, AntiAliasing, EAntiAliasing::MSAA4x, false);
CONFIG_DEFINE_LOCALISED("Video", bool, TransparencyAntiAliasing, true, false);
CONFIG_DEFINE("Video", uint32_t, AnisotropicFiltering, 16, false);
CONFIG_DEFINE_ENUM_LOCALISED("Video", EShadowResolution, ShadowResolution, EShadowResolution::x4096, false);
CONFIG_DEFINE_ENUM_LOCALISED("Video", EReflectionResolution, ReflectionResolution, EReflectionResolution::Half, false);
CONFIG_DEFINE_ENUM_LOCALISED("Video", ERadialBlur, RadialBlur, ERadialBlur::Original, false);

// reliberty's own settings.
// ExposureScale: extra tone-mapping exposure divisor; 1 = as the game renders (matches Xenia and
// the 360). It used to default to 2 to hide the missing RB_COLOR_INFO exponent bias (fixed).
CONFIG_DEFINE("Graphics", float, ExposureScale, 1.0f, false);
// DisplayGammaRamp: apply the gamma ramp the game programs into the 360's display output (as on the
// console); false uses a fixed curve. DisplayGammaType: what the game is told the TV is,
// 1 = sRGB, 2 = BT.709 (HDTV, like Xenia), 3 = power 2.22.
CONFIG_DEFINE("Graphics", bool, DisplayGammaRamp, true, false);
CONFIG_DEFINE("Graphics", int32_t, DisplayGammaType, 2, true);
// AdrenoGmemRendering: let Turnip (Adreno GPUs) render in tiles (GMEM). Off by default: direct
// (sysmem) rendering is faster for GTA IV's many small draws.
CONFIG_DEFINE("Graphics", bool, AdrenoGmemRendering, false, true);

CONFIG_DEFINE_HIDDEN("Codes", bool, DisableDWMRoundedCorners, false, true);

