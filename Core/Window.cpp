#include "Window.h"
#include <iostream>

Window::Window(const char* title, int width, int height)
{
	Init(title, width, height);
}

Window::~Window()
{
	Shutdown();
}

void Window::Init(const char* title, int width, int height)
{
    std::cout << "[DEBUG] Window::Init() - Initializing SDL..." << std::endl;
    // SDL3 returns true (1) on success, false (0) on failure
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO)) {
        std::cerr << "Error al inicializar SDL: " << SDL_GetError() << std::endl;
        return;
    }
    std::cout << "[DEBUG] SDL initialized successfully" << std::endl;

    // Request OpenGL 4.6 core profile context
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 6);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_DEBUG_FLAG);

    // Set other attributes (double buffer, depth size)
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);

    std::cout << "[DEBUG] Creating SDL window (" << width << "x" << height << ")..." << std::endl;
    std::cout << "[DEBUG] Requested OpenGL 4.6 Core Profile" << std::endl;
    
    mWindow = SDL_CreateWindow(title, width, height,
        SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_MAXIMIZED
    );

    if(!mWindow) {
        std::cerr << "Failed to create window: " << SDL_GetError() << std::endl;
        std::cerr << "[DEBUG] Trying with OpenGL 3.3 instead..." << std::endl;

        // Try with OpenGL 3.3 as fallback
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);

        mWindow = SDL_CreateWindow(title, width, height,
            SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_MAXIMIZED
        );
        
        if(!mWindow) {
            std::cerr << "Failed to create window with OpenGL 3.3: " << SDL_GetError() << std::endl;
            return;
        }
	}
    std::cout << "[DEBUG] Window created successfully" << std::endl;

    std::cout << "[DEBUG] Creating OpenGL context..." << std::endl;
    mGlContext = SDL_GL_CreateContext(mWindow);


    if (!mGlContext)
    {
        std::cerr << "No se pudo crear el contexto OpenGL: " << SDL_GetError() << std::endl;
        return;
    }
    std::cout << "[DEBUG] OpenGL context created successfully" << std::endl;

    std::cout << "[DEBUG] Initializing GLAD..." << std::endl;
    if (!gladLoadGLLoader((GLADloadproc)SDL_GL_GetProcAddress))
    {
        std::cerr << "Error al inicializar GLAD" << std::endl;
        return;
    }
    std::cout << "[DEBUG] GLAD initialized successfully" << std::endl;

    SDL_GL_MakeCurrent(mWindow, mGlContext);
    SDL_GL_SetSwapInterval(1);

    //SDL_StartTextInput(mWindow);
    std::cout << "[DEBUG] Window::Init() - Complete!" << std::endl;
}

void Window::Shutdown()
{
    SDL_GL_DestroyContext(mGlContext);
    //SDL_StopTextInput(mWindow);
    SDL_DestroyWindow(mWindow);
    SDL_Quit();
}
