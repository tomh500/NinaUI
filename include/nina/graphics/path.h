#pragma once

#include "../core/error.h"
#include "../core/types.h"

namespace NinaUI {

/// @brief 两点间的线性渐变，区间外镜像重复。端点坐标与图形使用同一坐标系。
struct LinearGradient {
    Point from;  ///< 起点。
    Point to;    ///< 终点，不能与起点重合。
    Color start; ///< 起点颜色。
    Color end;   ///< 终点颜色。

    /// @brief 同时指定两点及两种颜色，避免与 {红, 绿, 蓝, 透明度} 的填充写法混淆。
    constexpr LinearGradient(Point from_point, Point to_point, Color start_color, Color end_color) noexcept
        : from(from_point), to(to_point), start(start_color), end(end_color) {}
};

/// @brief 查询已选定的具体后端是否支持渐变。Auto 须先查询窗口或按钮的实际后端。
inline constexpr bool supports_gradient(GraphicsBackend backend) noexcept {
    return supports(backend) && (backend == GraphicsBackend::GDIPlus ||
                                 backend == GraphicsBackend::Direct2D || backend == GraphicsBackend::Cairo);
}

class Path;
namespace detail {
enum class PathVerb { move, line, cubic, close };

struct PathCommand {
    PathVerb verb;
    Point end{};
    Point control1{};
    Point control2{};
};

inline const std::vector<PathCommand>& commands(const Path& path) noexcept;
} // namespace detail

/// @brief 可复制、可跨帧复用的路径。只存放逻辑坐标和指令，绘制时才创建系统路径。
class Path {
public:
    /// @brief 开始一条子路径。连续移动只保留最后一个起点。
    Path& move_to(Point point) {
        if (!commands_.empty() && commands_.back().verb == detail::PathVerb::move) {
            commands_.back().end = point;
        } else {
            commands_.push_back({detail::PathVerb::move, point});
        }
        return *this;
    }

    /// @brief 从当前点连接直线。首次绘制或闭合后须先用 move_to 指定起点。
    Path& line_to(Point point) {
        require_start();
        commands_.push_back({detail::PathVerb::line, point});
        return *this;
    }

    /// @brief 用两个控制点确定弯曲方向，从当前点画一条三次贝塞尔曲线到终点。
    Path& cubic_to(Point control1, Point control2, Point end) {
        require_start();
        commands_.push_back({detail::PathVerb::cubic, end, control1, control2});
        return *this;
    }

    /// @brief 将当前子路径连回起点。没有尚未闭合的线段时报告 invalid_argument。
    Path& close() {
        require_start();
        if (commands_.back().verb == detail::PathVerb::move) {
            throw UIError(Error::invalid_argument, "Path::close");
        }
        commands_.push_back({detail::PathVerb::close});
        return *this;
    }

    /// @brief 判断有无可绘制的线段。仅有起点的路径视为空。
    bool empty() const noexcept {
        return commands_.size() < 2;
    }

    /// @brief 清空所有子路径，保留内存供下一次使用。
    void clear() noexcept {
        commands_.clear();
    }

private:
    friend const std::vector<detail::PathCommand>& detail::commands(const Path&) noexcept;
    void require_start() const {
        if (commands_.empty() || commands_.back().verb == detail::PathVerb::close) {
            throw UIError(Error::invalid_argument, "Path::move_to required");
        }
    }

    std::vector<detail::PathCommand> commands_;
};

inline const std::vector<detail::PathCommand>& detail::commands(const Path& path) noexcept {
    return path.commands_;
}

/// @brief 将路径的下一个起点移到指定位置。
inline void move_to(Path& path, Point point) {
    path.move_to(point);
}

/// @brief 将路径延长一条直线。
inline void line_to(Path& path, Point point) {
    path.line_to(point);
}

/// @brief 添加由两个控制点和终点指定的三次贝塞尔曲线。
inline void cubic_to(Path& path, Point control1, Point control2, Point end) {
    path.cubic_to(control1, control2, end);
}

/// @brief 闭合路径中最后一条尚未闭合的轮廓。
inline void close(Path& path) {
    path.close();
}

/// @brief 清空路径的全部指令。
inline void clear(Path& path) noexcept {
    path.clear();
}
} // namespace NinaUI
