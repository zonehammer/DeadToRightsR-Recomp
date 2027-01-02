// The world's own 30 steps a second under any frame rate (dtr_world.cpp).
#pragma once
#include <cstdint>
namespace dtr::world
{
    bool Held();                                          // this picture shows the world as it was
    float PictureSeconds();                               // how long the last picture took
    void EndOfFrame(uint8_t* base);
    void Turned(double right, double down, double perCount);   // the mouse has turned the view in this step
}
