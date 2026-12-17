#pragma once

#include <NinaUI>
#include <string>

namespace tutorial {
namespace ui = NinaUI;

/// @brief 自绘评分。绘制和命中判断共用圆心与半径，间隙和外接矩形的角都不响应。
class Rating {
public:
    /// @brief 让窗口转交鼠标和重绘事件。绑定后保持两个对象的位置不变，先析构窗口。
    void attach(ui::Window& window) {
        ui::on_paint(window, [this](ui::Canvas& canvas) {
            draw(canvas);
        });
        ui::on_mouse_down(window, [this, &window](ui::Point point) {
            if (click(point)) {
                ui::redraw(window);
            }
        });
    }

    /// @brief 当前画面显示的分数。
    std::string caption() const {
        return "你的评分    " + std::to_string(score_) + " / " + std::to_string(kCount);
    }

private:
    static constexpr int kCount = 5;
    static constexpr int kRadius = 22;

    static ui::Point center(int index) {
        return {60 * index, 98};
    }

    bool click(ui::Point point) {
        for (int i = 1; i <= kCount; ++i) {
            const auto p = center(i);
            // 用逻辑像素的中心判断命中。圆心为 180、半径为 22 时，横向覆盖 158 到 201。
            const double dx = point.x + 0.5 - p.x;
            const double dy = point.y + 0.5 - p.y;
            if (dx * dx + dy * dy <= kRadius * kRadius) {
                // 再点当前分数清零，点别的圆直接改分。
                score_ = score_ == i ? 0 : i;
                return true;
            }
        }
        return false;
    }

    void draw(ui::Canvas& canvas) const {
        const ui::Color active{10, 137, 126};
        const ui::Color idle{203, 216, 230};
        ui::fill_rect(canvas, {{0, 0}, {360, 160}}, {244, 248, 252});
        ui::draw_text(canvas, {{40, 24}, {280, 32}}, caption(), {28, 57, 83});
        for (int i = 1; i <= kCount; ++i) {
            ui::fill_circle(canvas, center(i), kRadius, i <= score_ ? active : idle);
        }
    }

    int score_ = 0;
};
} // namespace tutorial
