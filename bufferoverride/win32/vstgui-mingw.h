// Force-included into vstgui_win32.cpp only: what VSTGUI 4.14 expects from Microsoft's
// compiler and SDK that MinGW-w64 does not provide.
#pragma once

// standard and system headers first, so that the macros below cannot affect them
#include <codecvt>
#include <locale>
#include <windows.h>
#include <dcomp.h>
#include <dwrite_3.h>

// Microsoft source annotations
#define __maybenull
#define __out

// MinGW's dcomp.h lacks IDCompositionVisual3. VSTGUI only reaches it through
// QueryInterface, which fails for this made-up ID, so SetOpacity is never called.
// shortcut: no DirectComposition opacity fades, declare the real interface if they are missed
struct IDCompositionVisual3 : public IUnknown
{
	HRESULT SetOpacity(float) { return E_NOTIMPL; }
	HRESULT SetOpacity(IDCompositionAnimation*) { return E_NOTIMPL; }
};
__CRT_UUID_DECL(IDCompositionVisual3, 0x7d5a1c3e, 0x52b4, 0x4f0e, 0x9a, 0x61, 0x2b, 0x8e, 0x4d, 0x17, 0xc3, 0x05)
