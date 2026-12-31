#pragma once

#include "scene/Workshop.hpp"

#include <iomanip>
#include <sstream>

namespace parabrick {

struct HudText {
    std::string progress, title, mode, room, detail, toast;
    std::string_view help, shortcuts, banner;
    bool solved{};

    std::string windowTitle() const {
        return "ParaBrick 3D | " + progress + " " + title + " | " + mode + " | " + room
             + " | " + detail + (solved ? " | 已通关" : "");
    }
};

inline std::string objectName(MeshKind mesh) {
    switch (mesh) {
        case MeshKind::Cube: return "立方体";
        case MeshKind::Sphere: return "球体";
        case MeshKind::Cylinder: return "圆柱";
        case MeshKind::Cone: return "圆锥";
        case MeshKind::Prism: return "六棱柱";
        case MeshKind::Frustum: return "棱台";
        case MeshKind::Door: return "门构件";
        case MeshKind::Window: return "窗构件";
        case MeshKind::Wall: return "墙构件";
        case MeshKind::Floor: return "地面";
        case MeshKind::CustomObj: return "外部模型";
        case MeshKind::Nurbs: return "曲面";
    }
    throw std::invalid_argument("invalid mesh kind");
}

// HUD 统一按 1024 × 768 排版，缩略图的实际视口按可绘制尺寸换算。
struct PreviewLayout {
    static constexpr int left = 26, top = 104, width = 158;
    static constexpr int firstRow = 144, iconX = left + 11;
    static constexpr int labelX = left + 72, fontSize = 20;
    static constexpr int rowHeight(int count) { return count > 9 ? 50 : 57; }
    static constexpr int iconSize(int count) { return count > 9 ? 44 : 50; }
    static constexpr int halfRow(int count) { return iconSize(count) / 2 + 2; }
    static constexpr int centerY(int row, int count) { return firstRow + row * rowHeight(count) + rowHeight(count) / 2; }
    static constexpr int bottom(int count) { return firstRow + rowHeight(count) * count + 7; }
    static constexpr std::string_view title(Tool tool) {
        if (tool == Tool::File) return "文件操作";
        return tool == Tool::Level ? "建关画笔" : "建模物件";
    }
    static std::string label(Tool tool, std::size_t row) {
        if (tool == Tool::File) return fileActions.at(row);
        return tool == Tool::Level ? brushNames.at(row) : objectName(objectKinds.at(row));
    }
};

inline std::string number(float value, int precision = 2) {
    std::ostringstream stream;
    stream << std::fixed << std::setprecision(precision) << value;
    return stream.str();
}

inline std::string components(Vec3 value, int precision = 2) {
    return number(value.x, precision) + "  " + number(value.y, precision) + "  " + number(value.z, precision);
}

template<std::size_t N>
std::string colorName(const std::array<Palette, N>& palette, Vec3 color) {
    const auto index = colorIndex(palette, color);
    return index == N ? "自定义" : std::string(palette[index].name);
}

inline void workshopHud(HudText& hud, const Workshop& workshop, const Room& room, bool gamepad) {
    hud.shortcuts = gamepad ? "L1/R1 切工具   Y 居中   选择键 游玩"
                            : "1 建关   2 建模   3 变换   4 材质   5 光源   6 存取   Tab 游玩";
    const auto* selected = workshop.selected(room);
    hud.detail = selected ? objectName(selected->mesh) + " " + std::to_string(workshop.selection + 1)
                           + "/" + std::to_string(room.decorations.size()) : "未选中物体";
    const auto cursor = "光标 " + std::to_string(workshop.cursor.x) + "，" + std::to_string(workshop.cursor.y);
    switch (workshop.tool) {
        case Tool::File:
            hud.mode = "工坊 · 存取";
            hud.detail = cursor + "    " + hud.detail;
            hud.help = gamepad ? "上下 选择   X 下一项   A 执行" : "W/S 选择   T 下一项   空格 执行";
            break;
        case Tool::Level:
            hud.mode = "工坊 · 建关 · " + PreviewLayout::label(workshop.tool, workshop.previewIndex());
            hud.detail = "尺寸 " + std::to_string(room.width) + "×" + std::to_string(room.height) + "    " + cursor;
            if (workshop.brush == Brush::Size) {
                hud.help = gamepad ? "左右 调宽   上下 调高   X 换画笔   开始键 新建空图"
                                   : "A/D 调宽   W/S 调高   T 换画笔   V 新建空图";
            } else {
                hud.help = gamepad ? "十字键 移动   X 换画笔   A 放置   B 擦除   开始键 新建空图"
                                   : "WASD 移动   T 换画笔   空格 放置   Z 擦除   V 新建空图";
            }
            break;
        case Tool::Model:
            hud.mode = "工坊 · 建模 · " + objectName(objectKinds[workshop.item]);
            hud.help = "WASD 移动   T 换物体   空格 放置   Z 删除   . 选中   V 陈列";
            if (gamepad) {
                hud.help = room.decorations.empty() ? "十字键 移动   X 换物体   A 放置   B 删除   开始键 陈列"
                                                     : "十字键 移动   X 换物体   A 放置   B 删除   开始键 选中";
            }
            hud.detail = cursor + "    " + hud.detail;
            break;
        case Tool::Transform: {
            constexpr std::array modes{"平移", "旋转", "缩放", "控制点", "权重"};
            hud.mode = std::string("工坊 · 变换 · ") + modes[static_cast<std::size_t>(workshop.transformMode)];
            if (workshop.editingSurface() && selected && selected->nurbs) {
                if (workshop.transformMode == TransformMode::ControlPoint) {
                    hud.help = gamepad ? "十字键 拉动   B/A 升降   开始键 换点   X 切模式"
                                       : "WASD 拉动   N/M 升降   . 换点   T 切模式";
                } else {
                    hud.help = gamepad ? "十字键 选点   B/A 调权重   开始键 换物体   X 切模式"
                                       : "WASD 选点   N/M 调权重   . 换物体   T 切模式";
                }
                const auto point = workshop.controlPoint;
                hud.detail += "    第 " + std::to_string(point / 4 + 1) + " 行 " + std::to_string(point % 4 + 1)
                            + " 列    权重 " + number(selected->nurbs->weights[point], 1);
                break;
            }
            if (workshop.transformMode == TransformMode::Rotate) {
                hud.help = gamepad ? "上下 俯仰   左右 翻滚   B/A 偏航   X 切模式   开始键 选中"
                                   : "W/S 俯仰   A/D 翻滚   N/M 偏航   T 切模式   . 选中";
            } else {
                hud.help = gamepad ? "十字键 调红蓝轴   B/A 调绿轴   X 切模式   开始键 选中"
                                   : "WASD 调红蓝轴   N/M 调绿轴   T 切模式   . 选中";
            }
            if (!selected) break;
            const auto& t = selected->transform;
            if (workshop.transformMode == TransformMode::Move) hud.detail += "    位置 " + components(t.position);
            if (workshop.transformMode == TransformMode::Scale) hud.detail += "    尺寸 " + components(t.scale);
            if (workshop.transformMode == TransformMode::Rotate) {
                hud.detail += "    角度 " + components(Vec3{t.pitch, t.yaw, t.roll} * 57.29578F, 0);
            }
            break;
        }
        case Tool::Material:
            hud.mode = "工坊 · 材质";
            hud.help = gamepad ? "左右 配色   X 换纹理   上下 光泽度   B/A 自发光   开始键 选中"
                               : "A/D 配色   T 换纹理   W/S 光泽度   N/M 自发光   . 选中";
            if (selected) {
                const auto& m = selected->material;
                hud.mode += " · " + colorName(finishes, m.color);
                hud.mode += " · ";
                hud.mode += textureNames.at(static_cast<std::size_t>(m.texture));
                hud.detail += "    光泽度 " + number(m.shininess, 0) + "    自发光 " + number(m.emission, 1);
            }
            break;
        case Tool::Light: {
            const bool point = workshop.pointLight();
            const auto& light = point ? room.point : room.directional;
            const bool power = workshop.lightPower();
            hud.mode = point ? "工坊 · 光源 · 点光源" : "工坊 · 光源 · 方向光";
            hud.mode += power ? " · 调光" : (point ? " · 位置" : " · 方向");
            hud.detail = colorName(lightColors, light.color) + "    强度 " + number(light.intensity, 1)
                       + (point ? "    位置 " : "    方向 ") + components(light.vector);
            if (power) {
                hud.help = gamepad ? "左右 光色   上下 强度   X 切光源与调节项   开始键 复位视角"
                                   : "A/D 光色   W/S 强度   T 切光源与调节项";
            } else {
                hud.help = gamepad ? "左右 横移   上下 纵移   B/A 高度   X 切光源与调节项   开始键 复位视角"
                                   : "A/D 横移   W/S 纵移   N/M 高度   T 切光源与调节项";
            }
            break;
        }
    }
}

inline HudText hudText(const Level& level, std::size_t index, std::size_t count,
                       const Workshop& workshop, bool gamepad = false, std::size_t replaySteps = 0,
                       std::string toast = {}) {
    const auto digits = [](std::size_t n) { return (n < 10 ? "0" : "") + std::to_string(n); };
    const auto& solver = level.solver;
    const auto& room = level.rooms.at(solver.spot(parabox::PushSolver::playerId).room);
    HudText hud;
    if (index < count && level.id != "custom") hud.progress = "第 " + digits(index + 1) + "/" + digits(count) + " 关";
    hud.toast = std::move(toast);
    hud.title = level.title;
    hud.room = room.displayName;
    hud.solved = solver.isWin();
    if (replaySteps) {
        hud.mode = "回放中 " + std::to_string(solver.stepCount()) + "/" + std::to_string(replaySteps);
        hud.help = "按任意键结束回放";
    } else if (workshop.active) {
        workshopHud(hud, workshop, room, gamepad);
    } else {
        hud.mode = "游玩";
        hud.detail = "步数：" + std::to_string(solver.stepCount());
        hud.help = gamepad ? "十字键 移动   B 撤销   X 重置   L1/R1 切关   选择键 工坊"
                           : "WASD 移动   Z 撤销   R 重置   [ ] 切关   H 回放   P 截屏   Tab 工坊";
        if (hud.solved) {
            if (gamepad) hud.help = "十字键 移动   B 撤销   X 重置   Y 回放   L1/R1 切关   选择键 工坊";
            if (index + 1 == count) {
                hud.banner = gamepad ? "全部通关！按 A 重玩" : "全部通关！按 空格 重玩";
            } else {
                hud.banner = gamepad ? "已通关！按 A 进下一关" : "已通关！按 空格 进下一关";
            }
        }
    }
    return hud;
}

}
