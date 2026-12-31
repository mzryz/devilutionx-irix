/**
 * @file utils/gl_output.h
 *
 * SDL 1.2 only: shows the 8-bit picture of the game through OpenGL 1.1, scaled to the window or screen.
 */
#pragma once

#include <SDL.h>

namespace devilution {
namespace gl_output {

/**
 * @brief Opens an OpenGL window (or the full screen at the desktop's resolution) for a game picture of the given size.
 * @return false if OpenGL can't be used, a normal video mode has to be set then.
 */
bool Open(bool fullscreen, int width, int height);

/** @brief Stops using OpenGL. Must be called before a normal video mode is set. */
void Close();

bool IsActive();

/** @brief The 8-bit surface to draw to: the game's, or the film's while one plays. */
SDL_Surface *GetSurface();

/** @brief Draws to a separate surface of the film's size until `EndFilm`. */
void BeginFilm(int width, int height);
void EndFilm();

/** @brief Shows the current surface. */
void Present();

/** @brief Applies a changed "Scaling Quality" or "Integer Scaling". */
void UpdateScaling();

void WindowToGame(int &x, int &y);
void GameToWindow(int &x, int &y);

} // namespace gl_output
} // namespace devilution
