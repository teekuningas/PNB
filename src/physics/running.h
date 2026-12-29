#ifndef RUNNING_H
#define RUNNING_H

// How a man runs in a straight line: he gains speed steadily until he is at his own top speed, and keeps it. The engine
// steps bodies by this law and whoever judges a race asks the same one, so a race is judged by what will happen.
// Metres and ticks; speeds in metres a tick.

// His speed one tick on.
float running_speed_next(float speed, float top_speed);

// How far he is `ticks` from now, and how long `metres` take him, when he does `speed` now.
float running_metres(float speed, float top_speed, float ticks);
float running_ticks(float speed, float top_speed, float metres);

// What is left of a speed when he turns: the part of it that already goes the new way. (vx, vz) is his velocity and
// (dx, dz) where he is heading, of any length. A man who turns right round starts from nothing.
float running_speed_toward(float vx, float vz, float dx, float dz);

#endif /* RUNNING_H */
