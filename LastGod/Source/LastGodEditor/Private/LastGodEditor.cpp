// Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
#include "Modules/ModuleManager.h"
#include "DataDrivenShaderPlatformInfo.h"

// two conditions for the material node "ShaderPlatformInfo Switch", which decides while a material is cooked which of
// its two inputs a platform gets (Scripts/gles_masters.py puts it into the ground, fourteen of the foes' materials and five eye pieces).
// The engine offers it IsMobile, IsPC and IsConsole only, and it draws a material grey on EVERY platform when it meets a name it does
// not know. No phone is a PC or a console, so those two names carry what our materials ask, on top of their own meaning:
//   IsConsole  also true for Android's OpenGL ES (16 textures a material at most: the tiling detail as its mean colour)
//   IsPC       also true for every Android phone, OpenGL ES or Vulkan (none can read the scene's colour: the eye pieces' cheap way)
// The materials ask for each together with IsMobile, so a real PC or console keeps the full material, and iOS never
// sees a change.
class FLastGodEditorModule : public FDefaultModuleImpl
{
public:
	virtual void StartupModule() override
	{
		auto& Conditions = FGenericDataDrivenShaderPlatformInfo::PropertyToShaderPlatformFunctionMap;
		Conditions.FindOrAdd(TEXT("IsConsole")) = [](const FStaticShaderPlatform Platform)
		{
			return FDataDrivenShaderPlatformInfo::GetIsConsole(Platform) || FDataDrivenShaderPlatformInfo::GetIsAndroidOpenGLES(Platform);
		};
		Conditions.FindOrAdd(TEXT("IsPC")) = [](const FStaticShaderPlatform Platform)
		{
			return FDataDrivenShaderPlatformInfo::GetIsPC(Platform)
				|| (FDataDrivenShaderPlatformInfo::GetIsMobile(Platform) && FDataDrivenShaderPlatformInfo::GetNeedsOfflineCompiler(Platform));
		};
	}
};

IMPLEMENT_MODULE(FLastGodEditorModule, LastGodEditor);
