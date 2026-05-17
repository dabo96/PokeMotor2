#pragma once

#include "../stb_image.h"
#include <glad/glad.h>
#include <string>

enum class TextureFilter {
	NEAREST,
	LINEAR
};

enum class TextureWrap {
	REPEAT,
	CLAMP_TO_EDGE,
	MIRRORED_REPEAT
};

// class Texture {
// public:
// 	Texture(const std::string& filepath,
// 		TextureFilter filter = TextureFilter::LINEAR,
// 		TextureWrap wrap = TextureWrap::REPEAT);

//     // Create from memory
//     Texture(int width, int height, unsigned char* data,
//         TextureFilter filter = TextureFilter::NEAREST,
//         TextureWrap wrap = TextureWrap::REPEAT);
// 	~Texture();

// 	Texture(const Texture&) = delete;
// 	Texture& operator=(Texture&& other) noexcept;
// public:
// 	void bind(unsigned int slot = 0) const;
// 	void unbind() const;

// 	unsigned int getID() const { return textureId; }
// 	int getWidth() const { return width; }
// 	int getHeight() const { return height; }
// 	int getChannels() const { return channels; }
// 	const std::string& getFilePath() const { return filepath; }

// 	bool isValid() const { return textureId != 0; }

// 	void LoadTexture(TextureFilter filter, TextureWrap wrap);
// private:
// 	unsigned int textureId;
// 	int width, height, channels;
// 	std::string filepath;
// };