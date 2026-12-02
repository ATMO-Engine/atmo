#include "atmo_format.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <format>
#include <utility>
#include "project/file.hpp"
#include "project/file_system.hpp"
#include "spdlog/spdlog.h"

namespace atmo::image::extension
{
    namespace
    {
        constexpr std::size_t CHUNK_ID_SIZE = 4;
        constexpr std::string_view HEAD_CHUNK = "HEAD";
        constexpr std::string_view ANIMATION_CHUNK = "ANIM";
        constexpr std::size_t PIXEL_SIZE = 4;

        bool IsValidFps(float fps)
        {
            return std::isfinite(fps) && fps > 0.0f;
        }

        void ReadSize(Reader &reader, File &img)
        {
            const auto size_x = reader.pod<std::uint32_t>();
            const auto size_y = reader.pod<std::uint32_t>();
            if (size_x == 0 || size_y == 0)
                throw std::runtime_error("empty frame size");
            if (size_x > MAX_FRAME_SIZE || size_y > MAX_FRAME_SIZE)
                throw std::runtime_error("frame too large");

            img.size_x = static_cast<std::uint16_t>(size_x);
            img.size_y = static_cast<std::uint16_t>(size_y);
        }

        std::uint8_t ReadFrameCount(Reader &reader)
        {
            const auto count = reader.pod<std::uint32_t>();
            if (count > MAX_FRAME_COUNT)
                throw std::runtime_error("too many frames");
            return static_cast<std::uint8_t>(count);
        }

        std::uint32_t ReadLayerCount(Reader &reader)
        {
            const auto count = reader.pod<std::uint32_t>();
            if (count > MAX_LAYER_COUNT)
                throw std::runtime_error("too many layers");
            return count;
        }

        LoopMode ReadLoopMode(Reader &reader)
        {
            const auto mode = reader.pod<std::uint8_t>();
            return mode <= static_cast<std::uint8_t>(LoopMode::PingPong) ? static_cast<LoopMode>(mode) : LoopMode::Loop;
        }

        atmo::core::types::Color ReadPixel(Reader &reader)
        {
            const auto rgba = reader.pod<std::array<std::uint8_t, PIXEL_SIZE>>();
            return { rgba[0] / 255.0f, rgba[1] / 255.0f, rgba[2] / 255.0f, rgba[3] / 255.0f };
        }

        Layer ReadLayer(Reader &reader, const File &img, std::uint8_t frame_count)
        {
            Layer layer;
            layer.name = reader.string();
            layer.visible = reader.pod<std::uint8_t>() != 0;
            reader.need(std::size_t(frame_count) * img.size_x * img.size_y * PIXEL_SIZE);

            for (std::uint32_t f = 0; f < frame_count; f++) {
                Frame frame;
                frame.frame.resize(img.size_y);
                for (auto &row : frame.frame) {
                    row.reserve(img.size_x);
                    for (std::uint32_t x = 0; x < img.size_x; x++) row.push_back(ReadPixel(reader));
                }
                layer.frame_list.push_back(std::move(frame));
            }
            return layer;
        }

        Animation ReadAnimation(Reader &reader, const File &img)
        {
            Animation animation;
            animation.name = reader.string();
            animation.fps = reader.pod<float>();
            if (!IsValidFps(animation.fps))
                animation.fps = DEFAULT_FPS;
            animation.loop = ReadLoopMode(reader);
            animation.frame_nb = ReadFrameCount(reader);

            const auto layer_count = ReadLayerCount(reader);
            for (std::uint32_t l = 0; l < layer_count; l++) animation.layer_list.push_back(ReadLayer(reader, img, animation.frame_nb));
            return animation;
        }

        File ReadChunks(Reader &reader)
        {
            File img;
            bool has_head = false;

            while (!reader.atEnd()) {
                const std::string_view id = reader.bytes(CHUNK_ID_SIZE);
                const auto size = reader.pod<std::uint64_t>();
                Reader chunk(reader.bytes(size));

                if (has_head == (id == HEAD_CHUNK))
                    throw std::runtime_error("the first chunk, and only this one, must be HEAD");

                if (id == HEAD_CHUNK) {
                    ReadSize(chunk, img);
                    has_head = true;
                } else if (id == ANIMATION_CHUNK) {
                    img.animations.push_back(ReadAnimation(chunk, img));
                }
            }

            if (!has_head)
                throw std::runtime_error("unexpected end of file");
            return img;
        }

        /**
         * @brief Pads every frame of the animations from size_x * size_y to x * y, keeping them at the center
         */
        void PadAnimations(std::vector<Animation> &animations, std::uint16_t size_x, std::uint16_t size_y, std::uint16_t x, std::uint16_t y)
        {
            if (size_x == x && size_y == y)
                return;

            const auto left = static_cast<std::ptrdiff_t>((x - size_x) / 2);
            const std::size_t top = static_cast<std::size_t>((y - size_y) / 2);
            for (auto &animation : animations)
                for (auto &layer : animation.layer_list)
                    for (auto &frame : layer.frame_list) {
                        Frame padded;
                        padded.frame.assign(y, std::vector<atmo::core::types::Color>(x, atmo::core::types::Color::TRANSPARENT_COL));
                        for (std::size_t row = 0; row < frame.frame.size() && row < size_y; row++)
                            std::copy_n(
                                frame.frame[row].begin(), std::min<std::size_t>(frame.frame[row].size(), size_x), padded.frame[top + row].begin() + left);
                        frame = std::move(padded);
                    }
        }
    } // namespace

    std::array<std::uint8_t, 4> ToRgba8(const atmo::core::types::Color &color)
    {
        const auto to_byte = [](float value) { return static_cast<std::uint8_t>(std::lround(std::clamp(value, 0.0f, 1.0f) * 255.0f)); };
        return { to_byte(color.r), to_byte(color.g), to_byte(color.b), to_byte(color.a) };
    }

    Animation *AtmoFormat::currentAnimation()
    {
        return m_currentAnimation < m_img.animations.size() ? &m_img.animations[m_currentAnimation] : nullptr;
    }

    const Animation *AtmoFormat::currentAnimation() const
    {
        return m_currentAnimation < m_img.animations.size() ? &m_img.animations[m_currentAnimation] : nullptr;
    }

    std::vector<std::string> AtmoFormat::layerNames() const
    {
        std::vector<std::string> names;
        if (const auto *animation = currentAnimation())
            for (const auto &lay : animation->layer_list) names.push_back(lay.name);
        return names;
    }

    std::size_t AtmoFormat::frameCount() const
    {
        const auto *animation = currentAnimation();
        return animation ? animation->frame_nb : 0;
    }

    Frame AtmoFormat::blankFrame() const
    {
        Frame frame;

        frame.frame.assign(m_img.size_y, std::vector<atmo::core::types::Color>(m_img.size_x, atmo::core::types::Color::TRANSPARENT_COL));
        return frame;
    }

    Animation AtmoFormat::blankAnimation(const std::string &name) const
    {
        Layer layer;
        layer.name = "Layer 1";
        layer.frame_list.push_back(blankFrame());

        Animation animation;
        animation.name = name;
        animation.frame_nb = 1;
        animation.layer_list.push_back(std::move(layer));
        return animation;
    }

    void AtmoFormat::syncFrameCounts()
    {
        const auto count = frameCount();
        if (count == 0)
            m_currentFrame = 0;
        else if (m_currentFrame >= count)
            m_currentFrame = static_cast<std::uint8_t>(count - 1);
    }

    void AtmoFormat::reset(std::uint16_t x, std::uint16_t y)
    {
        m_img = {};
        m_img.size_x = x;
        m_img.size_y = y;
        m_currentAnimation = 0;
        m_currentLayer = 0;
        m_currentFrame = 0;

        m_img.animations.push_back(blankAnimation(std::string(DEFAULT_ANIMATION_NAME)));
    }

    Frame *AtmoFormat::currentFrame()
    {
        auto *animation = currentAnimation();
        if (!animation || m_currentLayer >= animation->layer_list.size() || m_currentFrame >= animation->layer_list[m_currentLayer].frame_list.size())
            return nullptr;

        return &animation->layer_list[m_currentLayer].frame_list[m_currentFrame];
    }

    const Frame *AtmoFormat::currentFrame() const
    {
        return const_cast<AtmoFormat *>(this)->currentFrame();
    }

    void AtmoFormat::BlendOnto(Frame &dst, const Frame &top)
    {
        for (std::size_t y = 0; y < dst.frame.size() && y < top.frame.size(); y++) {
            for (std::size_t x = 0; x < dst.frame[y].size() && x < top.frame[y].size(); x++) {
                const auto &src = top.frame[y][x];
                auto &out = dst.frame[y][x];

                const float outA = src.a + out.a * (1.0f - src.a);
                if (outA <= 0.0f) {
                    out = atmo::core::types::Color::TRANSPARENT_COL;
                    continue;
                }
                out.r = (src.r * src.a + out.r * out.a * (1.0f - src.a)) / outA;
                out.g = (src.g * src.a + out.g * out.a * (1.0f - src.a)) / outA;
                out.b = (src.b * src.a + out.b * out.a * (1.0f - src.a)) / outA;
                out.a = outA;
            }
        }
    }

    Frame AtmoFormat::renderAll() const
    {
        return renderFrame(m_currentFrame);
    }

    Frame AtmoFormat::renderFrame(std::uint8_t idx) const
    {
        Frame result = blankFrame();

        const auto *animation = currentAnimation();
        if (!animation)
            return result;

        for (auto lay = animation->layer_list.rbegin(); lay != animation->layer_list.rend(); ++lay) {
            if (!lay->visible || idx >= lay->frame_list.size())
                continue;
            BlendOnto(result, lay->frame_list[idx]);
        }

        return result;
    }

    std::vector<Frame> AtmoFormat::renderLayers(const std::vector<std::string> &layerNames) const
    {
        std::vector<Frame> result(frameCount(), blankFrame());

        const auto *animation = currentAnimation();
        if (!animation)
            return result;

        for (auto lay = animation->layer_list.rbegin(); lay != animation->layer_list.rend(); ++lay) {
            if (std::find(layerNames.begin(), layerNames.end(), lay->name) == layerNames.end())
                continue;
            for (std::size_t f = 0; f < result.size() && f < lay->frame_list.size(); f++) BlendOnto(result[f], lay->frame_list[f]);
        }

        return result;
    }

    std::vector<Frame> AtmoFormat::renderAnimation(const Animation &animation) const
    {
        std::vector<Frame> result(animation.frame_nb, blankFrame());

        for (auto lay = animation.layer_list.rbegin(); lay != animation.layer_list.rend(); ++lay) {
            if (!lay->visible)
                continue;
            for (std::size_t f = 0; f < result.size() && f < lay->frame_list.size(); f++) BlendOnto(result[f], lay->frame_list[f]);
        }

        return result;
    }

    void AtmoFormat::addLayer(const std::string &layerName)
    {
        auto *animation = currentAnimation();
        if (!animation) {
            spdlog::warn("No animation selected, {} not added", layerName);
            return;
        }

        if (animation->layer_list.size() >= MAX_LAYER_COUNT) {
            spdlog::warn("Layer limit reached, {} not added", layerName);
            return;
        }

        for (const auto &lay : animation->layer_list) {
            if (lay.name == layerName) {
                spdlog::warn("{} already exist, nothing added", layerName);
                return;
            }
        }

        Layer newLayer;
        newLayer.name = layerName;

        newLayer.frame_list.assign(animation->frame_nb, blankFrame());
        animation->layer_list.push_back(std::move(newLayer));
    }

    void AtmoFormat::renameLayer(const std::string &layerName, const std::string &newName)
    {
        auto *animation = currentAnimation();
        if (!animation)
            return;

        for (const auto &lay : animation->layer_list) {
            if (lay.name == newName) {
                spdlog::warn("{} already exist, rename ignored", newName);
                return;
            }
        }

        for (auto &lay : animation->layer_list) {
            if (lay.name == layerName) {
                lay.name = newName;
                return;
            }
        }

        spdlog::warn("{} not found, rename ignored", layerName);
    }

    void AtmoFormat::removeLayer(const std::string &layerName)
    {
        auto *animation = currentAnimation();
        if (!animation)
            return;

        auto &layers = animation->layer_list;
        auto it = std::find_if(layers.begin(), layers.end(), [&](const Layer &lay) { return lay.name == layerName; });

        if (it == layers.end()) {
            spdlog::warn("{} not found, nothing suppresed", layerName);
            return;
        }

        const auto idx = static_cast<std::uint8_t>(it - layers.begin());

        layers.erase(it);
        if (m_currentLayer > idx || (m_currentLayer == idx && m_currentLayer >= layers.size())) {
            if (m_currentLayer > 0) {
                m_currentLayer--;
            }
        }
    }

    void AtmoFormat::moveLayer(const std::string &layerName, std::uint8_t desiredPos)
    {
        auto *animation = currentAnimation();
        if (!animation)
            return;

        auto &layers = animation->layer_list;
        auto it = std::find_if(layers.begin(), layers.end(), [&](const Layer &lay) { return lay.name == layerName; });

        if (it == layers.end()) {
            spdlog::warn("{} not found, move ignored", layerName);
            return;
        }

        const auto from = static_cast<std::size_t>(it - layers.begin());
        const auto to = std::min<std::size_t>(desiredPos, layers.size() - 1);
        const std::string selected = layers[m_currentLayer].name;

        if (from < to)
            std::rotate(layers.begin() + from, layers.begin() + from + 1, layers.begin() + to + 1);
        else if (from > to)
            std::rotate(layers.begin() + to, layers.begin() + from, layers.begin() + from + 1);

        selectLayer(selected);
    }

    void AtmoFormat::selectLayer(const std::string &layerName)
    {
        const auto names = layerNames();
        for (std::size_t i = 0; i < names.size(); i++) {
            if (names[i] == layerName) {
                m_currentLayer = static_cast<std::uint8_t>(i);
                return;
            }
        }

        spdlog::warn("{} not found, selection unchanged", layerName);
    }

    void AtmoFormat::setLayerVisible(const std::string &layerName, bool visible)
    {
        if (auto *animation = currentAnimation()) {
            for (auto &lay : animation->layer_list) {
                if (lay.name == layerName) {
                    lay.visible = visible;
                    return;
                }
            }
        }

        spdlog::warn("{} not found, visibility unchanged", layerName);
    }

    bool AtmoFormat::isLayerVisible(const std::string &layerName) const
    {
        if (const auto *animation = currentAnimation()) {
            for (const auto &lay : animation->layer_list) {
                if (lay.name == layerName)
                    return lay.visible;
            }
        }

        return false;
    }

    Frame AtmoFormat::getFrame()
    {
        const Frame *frame = currentFrame();
        if (!frame) {
            spdlog::warn("No frame selected");
            return {};
        }

        return *frame;
    }

    void AtmoFormat::addFrame()
    {
        auto *animation = currentAnimation();
        if (!animation) {
            spdlog::warn("No animation selected, nothing added");
            return;
        }

        if (animation->frame_nb >= MAX_FRAME_COUNT) {
            spdlog::warn("Frame limit reached, nothing added");
            return;
        }

        const Frame frame = blankFrame();
        for (auto &lay : animation->layer_list) lay.frame_list.push_back(frame);

        animation->frame_nb++;
        syncFrameCounts();
    }

    void AtmoFormat::setFrameNumber(std::uint8_t size)
    {
        auto *animation = currentAnimation();
        if (!animation)
            return;

        const Frame frame = blankFrame();
        for (auto &lay : animation->layer_list) lay.frame_list.resize(size, frame);

        animation->frame_nb = size;
        syncFrameCounts();
    }

    void AtmoFormat::moveFrame(std::uint8_t idx, std::uint8_t newIdx)
    {
        auto *animation = currentAnimation();
        const auto count = frameCount();
        if (!animation || idx >= count || newIdx >= count) {
            spdlog::warn("Frame {} or {} out of range ({} frames), move ignored", idx, newIdx, count);
            return;
        }

        for (auto &lay : animation->layer_list) {
            auto begin = lay.frame_list.begin();
            if (idx < newIdx)
                std::rotate(begin + idx, begin + idx + 1, begin + newIdx + 1);
            else if (idx > newIdx)
                std::rotate(begin + newIdx, begin + idx, begin + idx + 1);
        }

        if (m_currentFrame == idx)
            m_currentFrame = newIdx;
        else if (idx < m_currentFrame && m_currentFrame <= newIdx)
            m_currentFrame--;
        else if (newIdx <= m_currentFrame && m_currentFrame < idx)
            m_currentFrame++;
    }

    void AtmoFormat::removeFrame(std::uint8_t idx)
    {
        auto *animation = currentAnimation();
        if (!animation || idx >= frameCount()) {
            spdlog::warn("Frame {} out of range, nothing suppresed", idx);
            return;
        }

        for (auto &lay : animation->layer_list) lay.frame_list.erase(lay.frame_list.begin() + idx);

        animation->frame_nb--;
        if (m_currentFrame > idx)
            m_currentFrame--;
        syncFrameCounts();
    }

    void AtmoFormat::selectFrame(std::uint8_t idx)
    {
        if (idx >= frameCount()) {
            spdlog::warn("Frame {} out of range, selection unchanged", idx);
            return;
        }

        m_currentFrame = idx;
    }

    void AtmoFormat::resizeFrame(std::uint16_t x, std::uint16_t y)
    {
        for (auto &animation : m_img.animations) {
            for (auto &lay : animation.layer_list) {
                for (auto &frame : lay.frame_list) {
                    frame.frame.resize(y);
                    for (auto &row : frame.frame) row.resize(x, atmo::core::types::Color::TRANSPARENT_COL);
                }
            }
        }

        m_img.size_x = x;
        m_img.size_y = y;
    }

    std::vector<std::string> AtmoFormat::appendAnimations(const AtmoFormat &other)
    {
        std::vector<Animation> added = other.m_img.animations;
        const std::uint16_t x = std::max(m_img.size_x, other.m_img.size_x);
        const std::uint16_t y = std::max(m_img.size_y, other.m_img.size_y);
        PadAnimations(added, other.m_img.size_x, other.m_img.size_y, x, y);
        PadAnimations(m_img.animations, m_img.size_x, m_img.size_y, x, y);
        m_img.size_x = x;
        m_img.size_y = y;

        std::vector<std::string> names;
        for (auto &animation : added) {
            const std::string base = animation.name.empty() ? std::string(DEFAULT_ANIMATION_NAME) : animation.name;
            animation.name = base;
            for (int n = 2; findAnimation(animation.name); ++n) animation.name = std::format("{}_{}", base, n);
            names.push_back(animation.name);
            m_img.animations.push_back(std::move(animation));
        }
        return names;
    }

    const Animation *AtmoFormat::findAnimation(std::string_view name) const
    {
        auto it = std::find_if(m_img.animations.begin(), m_img.animations.end(), [&](const Animation &animation) { return animation.name == name; });
        return it != m_img.animations.end() ? &*it : nullptr;
    }

    Animation *AtmoFormat::mutableAnimation(std::string_view name)
    {
        return const_cast<Animation *>(findAnimation(name));
    }

    bool AtmoFormat::addAnimation(const std::string &name)
    {
        if (name.empty() || findAnimation(name)) {
            spdlog::warn("Animation name \"{}\" is empty or already exist, nothing added", name);
            return false;
        }

        m_img.animations.push_back(blankAnimation(name));
        return true;
    }

    bool AtmoFormat::renameAnimation(const std::string &name, const std::string &newName)
    {
        auto *animation = mutableAnimation(name);
        if (!animation) {
            spdlog::warn("Animation {} not found, rename ignored", name);
            return false;
        }
        if (newName == name)
            return true;
        if (newName.empty() || findAnimation(newName)) {
            spdlog::warn("Animation name \"{}\" is empty or already exist, rename ignored", newName);
            return false;
        }

        animation->name = newName;
        return true;
    }

    bool AtmoFormat::removeAnimation(const std::string &name)
    {
        const auto *animation = findAnimation(name);
        if (!animation || m_img.animations.size() <= 1) {
            spdlog::warn("Animation {} not found or the only one, nothing removed", name);
            return false;
        }

        const auto idx = static_cast<std::size_t>(animation - m_img.animations.data());
        m_img.animations.erase(m_img.animations.begin() + static_cast<std::ptrdiff_t>(idx));

        if (idx < m_currentAnimation) {
            m_currentAnimation--;
        } else if (idx == m_currentAnimation) {
            m_currentAnimation = std::min(m_currentAnimation, m_img.animations.size() - 1);
            m_currentLayer = 0;
            m_currentFrame = 0;
        }
        return true;
    }

    bool AtmoFormat::selectAnimation(const std::string &name)
    {
        const auto *animation = findAnimation(name);
        if (!animation) {
            spdlog::warn("Animation {} not found, selection unchanged", name);
            return false;
        }

        m_currentAnimation = static_cast<std::size_t>(animation - m_img.animations.data());
        m_currentLayer = 0;
        m_currentFrame = 0;
        return true;
    }

    bool AtmoFormat::setAnimationPlayback(const std::string &name, float fps, LoopMode loop)
    {
        auto *animation = mutableAnimation(name);
        if (!animation || !IsValidFps(fps)) {
            spdlog::warn("Animation {} not found or invalid speed {}, playback unchanged", name, fps);
            return false;
        }

        animation->fps = fps;
        animation->loop = loop;
        return true;
    }

    AtmoFormat AtmoFormat::Parse(std::string_view bytes)
    {
        Reader reader(bytes);

        if (reader.bytes(sizeof(MAGIC)) != std::string_view(MAGIC, sizeof(MAGIC)))
            throw std::runtime_error("Not an atmo image");

        const auto version = reader.pod<std::uint32_t>();
        if (version != VERSION)
            throw std::runtime_error(std::format("unsupported version {}", version));

        AtmoFormat format;
        format.m_img = ReadChunks(reader);
        return format;
    }

    std::string AtmoFormat::serialize() const
    {
        Writer writer;
        for (char c : MAGIC) writer.pod(c);
        writer.pod(VERSION);

        Writer head;
        head.pod(static_cast<std::uint32_t>(m_img.size_x));
        head.pod(static_cast<std::uint32_t>(m_img.size_y));
        writer.chunk(HEAD_CHUNK, head);

        for (const auto &animation : m_img.animations) {
            Writer chunk;
            chunk.string(animation.name);
            chunk.pod(animation.fps);
            chunk.pod(static_cast<std::uint8_t>(animation.loop));
            chunk.pod(static_cast<std::uint32_t>(animation.frame_nb));
            chunk.pod(static_cast<std::uint32_t>(animation.layer_list.size()));

            for (const auto &layer : animation.layer_list) {
                chunk.string(layer.name);
                chunk.pod(static_cast<std::uint8_t>(layer.visible));

                for (std::size_t f = 0; f < animation.frame_nb; f++) {
                    static const Frame emptyFrame;
                    const Frame &frame = f < layer.frame_list.size() ? layer.frame_list[f] : emptyFrame;

                    for (std::uint32_t y = 0; y < m_img.size_y; y++) {
                        for (std::uint32_t x = 0; x < m_img.size_x; x++) {
                            const bool inBounds = y < frame.frame.size() && x < frame.frame[y].size();
                            chunk.pod(ToRgba8(inBounds ? frame.frame[y][x] : atmo::core::types::Color::TRANSPARENT_COL));
                        }
                    }
                }
            }
            writer.chunk(ANIMATION_CHUNK, chunk);
        }

        return writer.data();
    }

    bool AtmoFormat::load(std::string_view path)
    {
        try {
            atmo::project::File file = atmo::project::FileSystem::OpenFile(path);
            *this = Parse(file.readAll());
            return true;
        } catch (const std::exception &e) {
            spdlog::error("Failed to load atmo image \"{}\": {}", path, e.what());
            return false;
        }
    }

    bool AtmoFormat::save(std::string_view path) const
    {
        try {
            const std::string bytes = serialize();
            auto resolved = atmo::project::FileSystem::ResolvePath(path);
            atmo::project::File file(resolved.string(), std::ios::out | std::ios::binary | std::ios::trunc);
            file.write(bytes.data(), bytes.size());
            return true;
        } catch (const std::exception &e) {
            spdlog::error("Failed to save atmo image \"{}\": {}", path, e.what());
            return false;
        }
    }
} // namespace atmo::image::extension
