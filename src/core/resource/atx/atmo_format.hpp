#pragma once

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>
#include "core/types.hpp"

namespace atmo::image::extension
{

    /**  .atx binary layout (little-endian, as written by the host):

    char[8]   magic "ATMOIMG\0"
    uint32    version (1)
    chunks until the end of the file:
        char[4]   chunk id
        uint64    size of the chunk data
        data

    Chunks with an unknown id are skipped, so chunks can be added without changing the version.

    Example, a 32x32 character with 2 animations, "idle" (10 frames, 2 layers) and "run" (16 frames, 1 layer):

    offset   bytes    value               meaning

    --- File start, once per file -----------------------------------------------------------------
    0        8        "ATMOIMG\0"         magic
    8        4        1                   version

    --- HEAD, once per file, always the first chunk: the size of every frame -----------------------
    12       4        "HEAD"              chunk id
    16       8        8                   size of the data below
    24       4        32                  size_x, width of a frame
    28       4        32                  size_y, height of a frame

    --- ANIM, one per animation: its info, then its layers and their frames -----------------------
    32       4        "ANIM"              chunk id
    36       8        81962               size of the data below
    44       4        4                   length of the name
    48       4        "idle"              name, no '\0'
    52       4        8.0                 frames per second, float32
    56       1        1                   loop mode, see LoopMode
    57       4        10                  frame count, the same for every layer of this animation
    61       4        2                   layer count, then each layer, top layer first
    65       4        7                       length of the name
    69       7        "outline"               name, no '\0'
    76       1        1                       visible, 0 or 1
    77       4096     r g b a r g b a ..      frame 0: 32 * 32 pixels of 4 uint8, row by row
    4173     4096     r g b a r g b a ..      frame 1
    ...                                       frames 2 to 9
    41037    4        4                       second layer
    41041    4        "body"
    41045    1        1
    41046    40960    r g b a r g b a ..      its own frames, 0 to 9

    82006    4        "ANIM"              second animation
    82010    8        65565
    82018    4        3
    82022    3        "run"
    82025    4        12.0
    82029    1        1
    82030    4        16                  its own frame count
    82034    4        1                   its own layers
    82038    4        4
    82042    4        "body"
    82046    1        1
    82047    65536    r g b a r g b a ..      frames 0 to 15

    147583                                end of the file
    */

    constexpr char MAGIC[8] = { 'A', 'T', 'M', 'O', 'I', 'M', 'G', '\0' };
    constexpr std::uint32_t VERSION = 1;
    constexpr int MAX_FRAME_SIZE = UINT16_MAX;
    constexpr std::uint32_t MAX_FRAME_COUNT = UINT8_MAX;
    constexpr std::uint32_t MAX_LAYER_COUNT = UINT8_MAX;
    constexpr float DEFAULT_FPS = 12.0f;
    constexpr std::string_view DEFAULT_ANIMATION_NAME = "default";

    enum class LoopMode : std::uint8_t {
        Once = 0,
        Loop = 1,
        PingPong = 2
    };

    struct Frame {
        std::vector<std::vector<atmo::core::types::Color>> frame;
    };

    struct Layer {
        std::string name;
        bool visible = true;

        std::vector<Frame> frame_list;
    };

    struct Animation {
        std::string name;
        float fps = DEFAULT_FPS;
        LoopMode loop = LoopMode::Loop;

        std::uint8_t frame_nb = 0;
        std::vector<Layer> layer_list;
    };

    struct File {
        std::uint16_t size_x = 0;
        std::uint16_t size_y = 0;

        std::vector<Animation> animations;
    };

    /**
     * @brief Converts a color to 4 bytes (r, g, b, a), rounded to the nearest and clamped
     */
    std::array<std::uint8_t, 4> ToRgba8(const atmo::core::types::Color &color);

    class AtmoFormat
    {
    public:
        /**
         * @brief Replaces the image with a blank one made of a single layer and a single animation of one frame
         *
         * @param x Width of the frames
         * @param y Height of the frames
         */
        void reset(std::uint16_t x, std::uint16_t y);

        /**
         * @brief Gets the selected frame of the selected layer, for in place edition
         *
         * @return nullptr if there is no layer or no frame
         */
        Frame *currentFrame();
        const Frame *currentFrame() const;

        std::uint16_t width() const
        {
            return m_img.size_x;
        }
        std::uint16_t height() const
        {
            return m_img.size_y;
        }

        std::vector<std::string> layerNames() const;
        std::uint8_t currentLayer() const
        {
            return m_currentLayer;
        }

        /**
         * @return Number of frames of the selected animation
         */
        std::size_t frameCount() const;
        std::uint8_t currentFrameIndex() const
        {
            return m_currentFrame;
        }

        /**
         * @brief Blends the current frame of every visible layer into a single frame
         *
         * The last layer of the list is drawn first and the first layer ends up on top of all the others.
         *
         * @return A size_x * size_y frame
         */
        Frame renderAll() const;

        /**
         * @brief Same as renderAll for another frame of the selected animation
         *
         * @return A transparent frame if idx is past the last frame
         */
        Frame renderFrame(std::uint8_t idx) const;

        /**
         * @brief Alpha blends top over dst ("source over"), pixel by pixel
         */
        static void BlendOnto(Frame &dst, const Frame &top);

        /**
         * @brief Blends the given layers together, frame by frame, whatever their visibility
         *
         * Same order as renderAll, layers are drawn in list order and not in the order of layerNames.
         * Unknown names are ignored.
         *
         * @param layerNames Layers to blend
         * @return One size_x * size_y frame per frame of the selected animation, transparent if nothing matched
         */
        std::vector<Frame> renderLayers(const std::vector<std::string> &layerNames) const;

        /**
         * @brief Blends the visible layers of an animation, frame by frame, as a game shows them
         *
         * @param animation One of animations(), it doesn't have to be selected
         * @return One size_x * size_y frame per frame of the animation
         */
        std::vector<Frame> renderAnimation(const Animation &animation) const;

        void addLayer(const std::string &layerName);
        void renameLayer(const std::string &layerName, const std::string &newName);
        void removeLayer(const std::string &layerName);
        void moveLayer(const std::string &layerName, std::uint8_t desiredPos);
        void selectLayer(const std::string &layerName);
        void setLayerVisible(const std::string &layerName, bool visible);
        bool isLayerVisible(const std::string &layerName) const;

        Frame getFrame();
        void addFrame();
        void setFrameNumber(std::uint8_t size);
        void moveFrame(std::uint8_t idx, std::uint8_t newIdx);
        void removeFrame(std::uint8_t idx);
        void selectFrame(std::uint8_t idx);

        /**
         * @brief Changes the size of the frames of every animation
         */
        void resizeFrame(std::uint16_t x, std::uint16_t y);

        const std::vector<Animation> &animations() const
        {
            return m_img.animations;
        }
        std::size_t currentAnimationIndex() const
        {
            return m_currentAnimation;
        }

        /**
         * @return nullptr if no animation has this name
         */
        const Animation *findAnimation(std::string_view name) const;

        /**
         * @brief Adds an animation of one layer and one blank frame after the others, without selecting it
         *
         * @return false if the name is empty or already taken (nothing is added)
         */
        bool addAnimation(const std::string &name);

        /**
         * @return false if there is no such animation, or the new name is empty or already taken (nothing is changed)
         */
        bool renameAnimation(const std::string &name, const std::string &newName);

        /**
         * @return false if there is no such animation or it is the only one (nothing is removed)
         */
        bool removeAnimation(const std::string &name);

        /**
         * @brief Selects an animation, its first layer and its first frame
         *
         * @return false if there is no such animation (the selection is unchanged)
         */
        bool selectAnimation(const std::string &name);

        /**
         * @return false if there is no such animation or fps is not above 0 (nothing is changed)
         */
        bool setAnimationPlayback(const std::string &name, float fps, LoopMode loop);

        /**
         * @brief Adds the animations of another image after these ones, without changing the selection
         *
         * Frames take the largest width and the largest height of both images. Smaller frames are padded with transparent
         * pixels evenly around their center, the extra pixel of an odd padding going to the right or the bottom. An
         * animation whose name is taken gets a number: run_2, run_3...
         *
         * @return Names of the added animations, in order
         */
        std::vector<std::string> appendAnimations(const AtmoFormat &other);

        /**
         * @brief Reads the bytes of an .atx file
         *
         * @exception std::runtime_error If the bytes are malformed
         */
        static AtmoFormat Parse(std::string_view bytes);

        /**
         * @brief Gets the bytes of the .atx file of this image
         */
        std::string serialize() const;

        /**
         * @brief Loads an .atx image into m_img
         *
         * @param path Disk path or "project://...".
         * @return false if the file could not be opened or is malformed (m_img is left untouched).
         */
        bool load(std::string_view path);

        /**
         * @brief Saves m_img to an .atx image, overwriting the file if it exists
         *
         * @param path Disk path or "project://...".
         * @return false if the file could not be written.
         */
        bool save(std::string_view path) const;

    private:
        Frame blankFrame() const;

        /**
         * @brief Makes an animation of one layer and one blank frame
         */
        Animation blankAnimation(const std::string &name) const;

        void syncFrameCounts();

        /**
         * @return nullptr if there is no animation
         */
        Animation *currentAnimation();
        const Animation *currentAnimation() const;
        Animation *mutableAnimation(std::string_view name);

        File m_img;
        std::size_t m_currentAnimation = 0;
        std::uint8_t m_currentLayer = 0;
        std::uint8_t m_currentFrame = 0;
    };

    class Writer
    {
    public:
        /**
         * @brief Appends the raw bytes of a value to the buffer
         *
         * Only works for "plain old data" types (integers, floats, chars, simple structs like Color) that can be
         * copied byte by byte. Types owning memory (std::string, std::vector...) are rejected at compile time
         * since copying their bytes would only copy a pointer, not the content.
         *
         * @param value The value to append, it takes exactly sizeof(T) bytes
         */
        template <typename T> void pod(const T &value)
        {
            static_assert(std::is_trivially_copyable_v<T>);
            m_buffer.append(reinterpret_cast<const char *>(&value), sizeof(T));
        }

        /**
         * @brief Appends a string as its length (uint32) followed by its characters
         *
         * The length prefix lets the Reader know how many bytes to read back, no '\0' is written.
         *
         * @param str The string to append
         */
        void string(const std::string &str)
        {
            pod(static_cast<std::uint32_t>(str.size()));
            m_buffer.append(str);
        }

        /**
         * @brief Appends a chunk: its id, its size (uint64) and everything written in data
         *
         * @param id The 4 characters identifying the chunk
         * @param data Writer holding the data of the chunk
         */
        void chunk(std::string_view id, const Writer &data)
        {
            m_buffer.append(id);
            pod(static_cast<std::uint64_t>(data.m_buffer.size()));
            m_buffer.append(data.m_buffer);
        }

        /**
         * @brief Gets everything written so far
         *
         * @return The serialized bytes, ready to be written to a file
         */
        const std::string &data() const
        {
            return m_buffer;
        }

    private:
        std::string m_buffer;
    };

    class Reader
    {
    public:
        /**
         * @brief Creates a reader starting at the beginning of the buffer
         *
         * @param buffer The bytes to read from, usually the whole file content. They must outlive the reader.
         */
        explicit Reader(std::string_view buffer) : m_buffer(buffer) {}

        /**
         * @brief Reads the next sizeof(T) bytes as a T and moves the cursor past them
         *
         * Same restriction as Writer::pod, only plain old data types. The bytes are copied into a byte array
         * (the buffer isn't guaranteed to be aligned for T) then std::bit_cast turns them into a T, so T doesn't
         * need a default constructor (e.g. Color).
         *
         * @return The value read
         * @exception std::runtime_error If fewer than sizeof(T) bytes are left
         */
        template <typename T> T pod()
        {
            static_assert(std::is_trivially_copyable_v<T>);
            std::array<char, sizeof(T)> raw{};
            std::memcpy(raw.data(), bytes(sizeof(T)).data(), sizeof(T));
            return std::bit_cast<T>(raw);
        }

        /**
         * @brief Reads a string written by Writer::string (uint32 length then characters)
         *
         * @return The string read
         * @exception std::runtime_error If the buffer ends before the length or the characters
         */
        std::string string()
        {
            const auto size = pod<std::uint32_t>();
            return std::string(bytes(size));
        }

        /**
         * @brief Gets the next n bytes and moves the cursor past them
         *
         * @exception std::runtime_error If fewer than n bytes are left
         */
        std::string_view bytes(std::size_t n)
        {
            need(n);
            const std::string_view view = m_buffer.substr(m_pos, n);
            m_pos += n;
            return view;
        }

        bool atEnd() const
        {
            return m_pos == m_buffer.size();
        }

        /**
         * @brief Checks that at least n bytes are left to read, without moving the cursor
         *
         * Called by bytes, but also useful before a big loop (e.g. all the pixels of a frame) to reject a bad file
         * before allocating memory for data that isn't there.
         *
         * @param n Number of bytes that must be available
         * @exception std::runtime_error If fewer than n bytes are left
         */
        void need(std::size_t n) const
        {
            if (n > m_buffer.size() - m_pos)
                throw std::runtime_error("unexpected end of file");
        }

    private:
        std::string_view m_buffer;
        std::size_t m_pos = 0;
    };
} // namespace atmo::image::extension
