#pragma once
#include <string>

namespace dtr::prompts
{
    // What the left stick, its click and Start are called on the controller or keyboard in use.
    struct Names { std::string stick, press, start; };
    Names NamesInUse();
}
