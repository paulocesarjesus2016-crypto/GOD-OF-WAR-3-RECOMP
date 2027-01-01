#include "res.h"

#include <windows.h>

namespace res {

bool Find(int id, const void** data, size_t* size)
{
    HRSRC h = FindResourceW(nullptr, MAKEINTRESOURCEW(id), RT_RCDATA);
    if (!h) return false;
    DWORD sz = SizeofResource(nullptr, h);
    if (sz == 0) return false;
    HGLOBAL g = LoadResource(nullptr, h);
    if (!g) return false;
    void* p = LockResource(g);
    if (!p) return false;
    if (data) *data = p;
    if (size) *size = (size_t)sz;
    return true;
}

bool Has(int id)
{
    return Find(id, nullptr, nullptr);
}

size_t Size(int id)
{
    size_t sz = 0;
    return Find(id, nullptr, &sz) ? sz : 0;
}

}  // namespace res
