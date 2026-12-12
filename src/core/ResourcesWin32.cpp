#include "core/Resources.h"

#include <windows.h>

#include "resource.h"

namespace {
    resources::Bytes Load(int id) {
        HRSRC       res  = FindResourceW(nullptr, MAKEINTRESOURCEW(id), RT_RCDATA);
        HGLOBAL     mem  = res ? LoadResource(nullptr, res) : nullptr;
        const auto* data = mem ? static_cast<const unsigned char*>(LockResource(mem)) : nullptr;
        const DWORD size = res ? SizeofResource(nullptr, res) : 0;
        if (!data || size == 0) return {};
        return {data, size};
    }
}

namespace resources {
    Bytes FontRegular() { return Load(IDR_FONT_REGULAR); }
    Bytes FontMedium() { return Load(IDR_FONT_MEDIUM); }
    Bytes FontPixel() { return Load(IDR_FONT_PIXEL); }
    Bytes Payload() { return Load(IDR_PAYLOAD); }
}
