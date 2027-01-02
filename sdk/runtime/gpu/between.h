// Pictures between two steps of a title that moves its world on less often than it draws: each draw's float
// constants (places, bones, the camera, lights) are blended from those the same draw had a step before. The title's
// thread sets these before a picture's first draw.
#pragma once
namespace gpu::between {
inline bool on = false;        // blend at all
inline bool stepped = false;   // the world has moved on for this picture
inline unsigned picture = 0;   // counts them
inline bool cut = false;       // the view jumped with that step: nothing in between
inline float at = 1;           // 0 the step before, 1 the newest
// What the mouse has turned the view since the newest step, put on top of the blended picture: radians right and
// down, about a point of the world.
inline double right = 0, down = 0, about[3]{};
inline bool turns = false;
// A pixel shader that smears the picture along its movement since the step before, by the matrix from here to there in
// four constants: it gets this much of it, as long as a picture is shown.
inline unsigned long long blur_shader = 0;
inline unsigned blur_at = 0;
inline float blur = 1;
struct Counts { unsigned same, closest, none, changed; };
inline Counts counts{};        // the picture before's, below the one being drawn
inline Counts last{};
}
