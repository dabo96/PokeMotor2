#include "Texture.h"
#include <iostream>

// Texture::Texture(const std::string& filepath, TextureFilter filter, TextureWrap wrap)
// 	: textureId(0), width(0), height(0), channels(0), filepath(filepath)
// {
// 	LoadTexture(filter, wrap);
// }

// Texture::Texture(int width, int height, unsigned char* data, TextureFilter filter, TextureWrap wrap)
//     : width(width), height(height), channels(4), filepath("memory"), textureId(0)
// {
//     glGenTextures(1, &textureId);
//     glBindTexture(GL_TEXTURE_2D, textureId);

//     int filterEnum = (filter == TextureFilter::LINEAR) ? GL_LINEAR : GL_NEAREST;
//     glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filterEnum);
//     glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filterEnum); // Use same for mag

//     int wrapEnum = (wrap == TextureWrap::REPEAT) ? GL_REPEAT : (wrap == TextureWrap::MIRRORED_REPEAT) ? GL_MIRRORED_REPEAT : GL_CLAMP_TO_EDGE;
//     glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrapEnum);
//     glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrapEnum);

//     if (data)
//         glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
//     else
//         std::cerr << "Texture Warning: Created from null data" << std::endl;
        
//     glBindTexture(GL_TEXTURE_2D, 0);
// }

// Texture::~Texture()
// {
//     if (textureId != 0) {
//         glDeleteTextures(1, &textureId);
//         std::cout << "Textura destruida: " << filepath << std::endl;
//     }
// }

// Texture& Texture::operator=(Texture&& other) noexcept
// {
//     if (this != &other)
//     {
//         // Libera el recurso actual
//         if (textureId != 0)
//         {
//             glDeleteTextures(1, &textureId);
//         }

//         // Mueve los datos
//         textureId = other.textureId;
//         width = other.width;
//         height = other.height;
//         channels = other.channels;
//         filepath = std::move(other.filepath);

//         // Deja el objeto origen en estado válido
//         other.textureId = 0;
//         other.width = 0;
//         other.height = 0;
//         other.channels = 0;
//     }

//     return *this;
// }

// void Texture::bind(unsigned int slot) const
// {
//     glActiveTexture(GL_TEXTURE0 + slot);
//     glBindTexture(GL_TEXTURE_2D, textureId);
// }

// void Texture::unbind() const
// {
//     glBindTexture(GL_TEXTURE_2D, 0);
// }

// void Texture::LoadTexture(TextureFilter filter, TextureWrap wrap)
// {
//     glGenTextures(1, &textureId);
//     glBindTexture(GL_TEXTURE_2D, textureId);

//     GLint wrapMode;

//     switch (wrap)
//     {   
//     case TextureWrap::REPEAT:
//         wrapMode = GL_REPEAT;
//         break;
//     case TextureWrap::CLAMP_TO_EDGE:
//         wrapMode = GL_CLAMP_TO_EDGE;
//         break;
//     case TextureWrap::MIRRORED_REPEAT:
//         wrapMode = GL_MIRRORED_REPEAT;
//         break;
//     default:
//         wrapMode = GL_REPEAT;
//     }

//     // Configurar wrapping (qué pasa fuera de 0-1)
//     glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrapMode);
//     glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrapMode);

//     if (filter == TextureFilter::NEAREST) {
//         glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
//         glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
//     }
//     else {
//         glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
//         glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
//     }

//     // Cargar imagen con stb_image
//     stbi_set_flip_vertically_on_load(false);  // Voltear Y (OpenGL usa origen abajo)

//     unsigned char* data = stbi_load(filepath.c_str(), &width, &height, &channels, 0);

//     if (data) {
//         // Determinar formato según canales
//         GLenum format;
//         switch (channels) {
//         case 1: format = GL_RED; break;
//         case 3: format = GL_RGB; break;
//         case 4: format = GL_RGBA; break;
//         default:
//             std::cerr << "Formato de textura no soportado: " << channels << " canales" << std::endl;
//             stbi_image_free(data);
//             return;
//         }

//         // Subir textura a GPU
//         glTexImage2D(GL_TEXTURE_2D, 0, format, width, height, 0, format, GL_UNSIGNED_BYTE, data);

//         if (filter == TextureFilter::LINEAR) {
//             glGenerateMipmap(GL_TEXTURE_2D);
//         }

//         std::cout << "Textura cargada: " << filepath << " (" << width << "x" << height << ", " << channels << " canales)" << std::endl;
//     }
//     else {
//         std::cerr << "Error al cargar textura: " << filepath << std::endl;
//         textureId = 0;
//     }

//     stbi_image_free(data);
//     glBindTexture(GL_TEXTURE_2D, 0);
// }
