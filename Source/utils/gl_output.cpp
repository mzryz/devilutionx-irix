/**
 * @file utils/gl_output.cpp
 *
 * The game keeps drawing its 8-bit picture on the CPU. Here the parts that changed get their colors,
 * go into one texture, and OpenGL scales that to the window. Only OpenGL 1.1 is needed.
 */
#include "utils/gl_output.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>

#include <SDL_opengl.h>

#include "options.h"
#include "utils/log.hpp"
#include "utils/sdl_ptrs.h"
#include "utils/ui_fwd.h"

namespace devilution {

extern SDL_Surface *ghMainWnd;

namespace gl_output {

namespace {

#define DVL_GL_FUNCTIONS(F)                                                                                     \
	F(void, Begin, (GLenum))                                                                                    \
	F(void, BindTexture, (GLenum, GLuint))                                                                      \
	F(void, Clear, (GLbitfield))                                                                                \
	F(void, ClearColor, (GLclampf, GLclampf, GLclampf, GLclampf))                                               \
	F(void, Disable, (GLenum))                                                                                  \
	F(void, Enable, (GLenum))                                                                                   \
	F(void, End, (void) )                                                                                       \
	F(void, GenTextures, (GLsizei, GLuint *) )                                                                  \
	F(void, GetIntegerv, (GLenum, GLint *) )                                                                    \
	F(const GLubyte *, GetString, (GLenum))                                                                     \
	F(void, LoadIdentity, (void) )                                                                              \
	F(void, MatrixMode, (GLenum))                                                                               \
	F(void, Ortho, (GLdouble, GLdouble, GLdouble, GLdouble, GLdouble, GLdouble))                                \
	F(void, PixelStorei, (GLenum, GLint))                                                                       \
	F(void, TexCoord2f, (GLfloat, GLfloat))                                                                     \
	F(void, TexEnvi, (GLenum, GLenum, GLint))                                                                   \
	F(void, TexImage2D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const GLvoid *) )       \
	F(void, TexParameteri, (GLenum, GLenum, GLint))                                                             \
	F(void, TexSubImage2D, (GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const GLvoid *) )    \
	F(void, Vertex2f, (GLfloat, GLfloat))                                                                       \
	F(void, Viewport, (GLint, GLint, GLsizei, GLsizei))

#define DVL_GL_MEMBER(ret, name, args) ret(APIENTRY *name) args;
struct {
	DVL_GL_FUNCTIONS(DVL_GL_MEMBER)
} gl;

/** Rows that are compared and uploaded together */
constexpr int BandHeight = 16;

/** One 8-bit surface with its texture */
struct Picture {
	SDLSurfaceUniquePtr surface;
	GLuint texture = 0;
	int textureWidth = 0;
	int textureHeight = 0;
	/** What the texture shows */
	std::vector<uint8_t> shown;
	uint32_t shownColors[256];
	bool allChanged = true;
};

bool active = false;
Picture game;
Picture film;
bool filmPlays = false;
int desktopWidth = 0;
int desktopHeight = 0;
int maxTextureSize = 0;
std::vector<uint32_t> converted;
bool stats = false;

Picture &Current()
{
	return filmPlays ? film : game;
}

bool LoadFunctions()
{
#define DVL_GL_LOAD(ret, name, args)                                              \
	*reinterpret_cast<void **>(&gl.name) = SDL_GL_GetProcAddress("gl" #name);     \
	if (gl.name == nullptr) {                                                     \
		LogError("OpenGL: gl" #name " is missing");                               \
		return false;                                                             \
	}
	DVL_GL_FUNCTIONS(DVL_GL_LOAD)
	return true;
}

SDL_Rect Destination(const Picture &picture)
{
	const int w = picture.surface->w;
	const int h = picture.surface->h;
	const int windowW = ghMainWnd->w;
	const int windowH = ghMainWnd->h;
	int destW;
	int destH;
	const int factor = std::min(windowW / w, windowH / h);
	if (*sgOptions.Graphics.integerScaling && factor >= 1) {
		destW = w * factor;
		destH = h * factor;
	} else if (windowW * h > windowH * w) {
		destW = w * windowH / h;
		destH = windowH;
	} else {
		destW = windowW;
		destH = h * windowW / w;
	}
	SDL_Rect result;
	result.x = (windowW - destW) / 2;
	result.y = (windowH - destH) / 2;
	result.w = destW;
	result.h = destH;
	return result;
}

void SetFilter()
{
	const GLint filter = *sgOptions.Graphics.scaleQuality == ScalingQuality::NearestPixel ? GL_NEAREST : GL_LINEAR;
	gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
	gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
}

void CreateTexture(Picture &picture)
{
	picture.textureWidth = 64;
	while (picture.textureWidth < picture.surface->w)
		picture.textureWidth *= 2;
	picture.textureHeight = 64;
	while (picture.textureHeight < picture.surface->h)
		picture.textureHeight *= 2;
	gl.GenTextures(1, &picture.texture);
	gl.BindTexture(GL_TEXTURE_2D, picture.texture);
	SetFilter();
	gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, picture.textureWidth, picture.textureHeight, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
	picture.allChanged = true;
}

bool SetSize(Picture &picture, int width, int height)
{
	if (picture.surface == nullptr || picture.surface->w != width || picture.surface->h != height) {
		picture.surface = SDLSurfaceUniquePtr { SDL_CreateRGBSurface(SDL_SWSURFACE, width, height, 8, 0, 0, 0, 0) };
		if (picture.surface == nullptr)
			return false;
		SDL_FillRect(picture.surface.get(), nullptr, 0);
		picture.shown.assign(static_cast<size_t>(width) * height, 0);
		picture.texture = 0; // unused ones go away with the context
	}
	picture.allChanged = true;
	return true;
}

/** @brief Puts what changed since the last time into the texture; returns the number of rows. */
int Upload(Picture &picture)
{
	SDL_Surface *surface = picture.surface.get();
	const int w = surface->w;
	const int h = surface->h;

	uint32_t colors[256];
	const SDL_Palette *palette = surface->format->palette;
	for (int i = 0; i < 256; i++) {
		// In memory always red, green, blue, alpha.
		const uint8_t bytes[4] = { palette->colors[i].r, palette->colors[i].g, palette->colors[i].b, 255 };
		std::memcpy(&colors[i], bytes, 4);
	}
	const bool all = picture.allChanged || std::memcmp(colors, picture.shownColors, sizeof(colors)) != 0;
	picture.allChanged = false;
	std::memcpy(picture.shownColors, colors, sizeof(colors));

	converted.resize(static_cast<size_t>(w) * h);
	int start = -1;
	int uploaded = 0;
	const auto *pixels = static_cast<const uint8_t *>(surface->pixels);
	for (int y = 0; y <= h; y += BandHeight) {
		const int rows = std::min(BandHeight, h - y);
		bool changed = false;
		for (int row = y; row < y + rows; row++) {
			const uint8_t *src = pixels + static_cast<size_t>(row) * surface->pitch;
			uint8_t *old = &picture.shown[static_cast<size_t>(row) * w];
			if (changed || all || std::memcmp(old, src, w) != 0) {
				if (!changed) {
					changed = true;
					row = y - 1; // the whole band
					continue;
				}
				std::memcpy(old, src, w);
				uint32_t *dst = &converted[static_cast<size_t>(row) * w];
				for (int x = 0; x < w; x++)
					dst[x] = colors[src[x]];
			}
		}
		if (changed) {
			if (start == -1)
				start = y;
		}
		const bool last = y + BandHeight > h || rows == 0;
		if (start != -1 && (!changed || last)) {
			const int end = changed ? y + rows : y;
			gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, start, w, end - start, GL_RGBA, GL_UNSIGNED_BYTE, &converted[static_cast<size_t>(start) * w]);
			uploaded += end - start;
			start = -1;
		}
	}
	return uploaded;
}

} // namespace

bool Open(bool fullscreen, int width, int height)
{
	if (desktopWidth == 0) {
		// Before the first video mode this is the desktop's size.
		const SDL_VideoInfo *info = SDL_GetVideoInfo();
		if (info == nullptr || info->current_w <= 0)
			return false;
		desktopWidth = info->current_w;
		desktopHeight = info->current_h;
		stats = std::getenv("DEVILUTIONX_GL_STATS") != nullptr;
	}

	const int windowW = fullscreen ? desktopWidth : width;
	const int windowH = fullscreen ? desktopHeight : height;
	SDL_Surface *mode = nullptr;
	for (const int depth : { 8, 5, 1 }) {
		SDL_GL_SetAttribute(SDL_GL_RED_SIZE, depth);
		SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, depth);
		SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, depth);
		SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 0);
		SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
		SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
		mode = SDL_SetVideoMode(windowW, windowH, 0, SDL_OPENGL | (fullscreen ? SDL_FULLSCREEN : 0));
		if (mode != nullptr)
			break;
	}
	if (mode == nullptr || !LoadFunctions()) {
		LogError("OpenGL can't be used: {}", SDL_GetError());
		SDL_ClearError();
		Close();
		return false;
	}
	ghMainWnd = mode;

	gl.GetIntegerv(GL_MAX_TEXTURE_SIZE, &maxTextureSize);
	if (width > maxTextureSize || height > maxTextureSize || !SetSize(game, width, height)) {
		LogError("OpenGL: no texture for {}x{}", width, height);
		Close();
		return false;
	}
	// A new context has no textures.
	game.texture = 0;
	film.texture = 0;

	gl.Viewport(0, 0, windowW, windowH);
	gl.MatrixMode(GL_PROJECTION);
	gl.LoadIdentity();
	gl.Ortho(0, windowW, windowH, 0, -1, 1);
	gl.MatrixMode(GL_MODELVIEW);
	gl.LoadIdentity();
	gl.Disable(GL_DEPTH_TEST);
	gl.Disable(GL_BLEND);
	gl.Disable(GL_DITHER);
	gl.Enable(GL_TEXTURE_2D);
	gl.TexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
	gl.PixelStorei(GL_UNPACK_ALIGNMENT, 4);
	gl.ClearColor(0, 0, 0, 0);

	const auto *name = reinterpret_cast<const char *>(gl.GetString(GL_RENDERER));
	const auto *version = reinterpret_cast<const char *>(gl.GetString(GL_VERSION));
	Log("OpenGL output: {}x{} shown at {}x{}, {}, OpenGL {}", width, height, windowW, windowH,
	    name != nullptr ? name : "?", version != nullptr ? version : "?");
	active = true;
	return true;
}

void Close()
{
	active = false;
	filmPlays = false;
	game = {};
	film = {};
}

bool IsActive()
{
	return active;
}

SDL_Surface *GetSurface()
{
	return Current().surface.get();
}

void BeginFilm(int width, int height)
{
	filmPlays = width <= maxTextureSize && height <= maxTextureSize && SetSize(film, width, height);
}

void EndFilm()
{
	filmPlays = false;
	game.allChanged = true;
}

void UpdateScaling()
{
	if (!active)
		return;
	for (Picture *picture : { &game, &film }) {
		if (picture->texture == 0)
			continue;
		gl.BindTexture(GL_TEXTURE_2D, picture->texture);
		SetFilter();
	}
}

void Present()
{
	const uint32_t t0 = SDL_GetTicks();
	Picture &picture = Current();
	if (picture.texture == 0)
		CreateTexture(picture);
	else
		gl.BindTexture(GL_TEXTURE_2D, picture.texture);
	const int rows = Upload(picture);
	const uint32_t t1 = SDL_GetTicks();

	const SDL_Rect dest = Destination(picture);
	if (dest.w != ghMainWnd->w || dest.h != ghMainWnd->h)
		gl.Clear(GL_COLOR_BUFFER_BIT);
	// Filtering must not reach the unused part of the texture.
	const float inset = *sgOptions.Graphics.scaleQuality == ScalingQuality::NearestPixel ? 0.F : 0.5F;
	const float s0 = inset / picture.textureWidth;
	const float v0 = inset / picture.textureHeight;
	const float s1 = (picture.surface->w - inset) / picture.textureWidth;
	const float v1 = (picture.surface->h - inset) / picture.textureHeight;
	const auto x0 = static_cast<float>(dest.x);
	const auto y0 = static_cast<float>(dest.y);
	const float x1 = x0 + dest.w;
	const float y1 = y0 + dest.h;
	gl.Begin(GL_QUADS);
	gl.TexCoord2f(s0, v0);
	gl.Vertex2f(x0, y0);
	gl.TexCoord2f(s1, v0);
	gl.Vertex2f(x1, y0);
	gl.TexCoord2f(s1, v1);
	gl.Vertex2f(x1, y1);
	gl.TexCoord2f(s0, v1);
	gl.Vertex2f(x0, y1);
	gl.End();
	SDL_GL_SwapBuffers();

	if (stats) {
		static uint32_t frames, uploadMs, swapMs, rowSum, since;
		frames++;
		uploadMs += t1 - t0;
		swapMs += SDL_GetTicks() - t1;
		rowSum += rows;
		if (frames == 200) {
			const uint32_t now = SDL_GetTicks();
			Log("OpenGL output: {:.1f} ms a frame, of that upload {:.1f} ({} rows), draw and swap {:.1f}",
			    (now - since) / 200.0, uploadMs / 200.0, rowSum / 200, swapMs / 200.0);
			frames = uploadMs = swapMs = rowSum = 0;
			since = now;
		}
	}
}

void WindowToGame(int &x, int &y)
{
	const Picture &picture = Current();
	const SDL_Rect dest = Destination(picture);
	x = std::clamp((x - dest.x) * picture.surface->w / dest.w, 0, picture.surface->w - 1);
	y = std::clamp((y - dest.y) * picture.surface->h / dest.h, 0, picture.surface->h - 1);
}

void GameToWindow(int &x, int &y)
{
	const Picture &picture = Current();
	const SDL_Rect dest = Destination(picture);
	// The middle of the pixel, so that `WindowToGame` gives the same one back.
	x = dest.x + (2 * x + 1) * dest.w / (2 * picture.surface->w);
	y = dest.y + (2 * y + 1) * dest.h / (2 * picture.surface->h);
}

} // namespace gl_output
} // namespace devilution
