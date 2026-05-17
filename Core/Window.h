#pragma once

#include <SDL3/SDL.h>
#include <algorithm>
#include <glad/glad.h>

class Window
{
public:
	Window(const char* title, int width, int height);
	~Window();
	void Init(const char* title, int width, int height);
	void Shutdown();

public:
	SDL_Window* GetSDLWindow() const { return mWindow; }
	SDL_Renderer* GetSDLRenderer() const { return mRenderer; }
	SDL_GLContext GetGLContext() const { return mGlContext; }
	bool IsRunning() const { return isRunning; }
	void SetRunning(bool running) { isRunning = running; }

	int getWidth() const {
		int w;
		SDL_GetWindowSize(mWindow, &w, nullptr);
		return w;
	}

	int getHeight() const {
		int h;
		SDL_GetWindowSize(mWindow, nullptr, &h);
		return h;
	}
private:
	SDL_Window* mWindow;
	SDL_Renderer* mRenderer;
	SDL_GLContext mGlContext;
	bool isRunning;
	
};