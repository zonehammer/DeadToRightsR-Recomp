#pragma once
#include <cstdint>
#include <string>

namespace dtr::words
{
    // What Start is called on the controller or keyboard in use ("Press START").
    void SetStart(uint8_t* base, const std::string& name);
}
