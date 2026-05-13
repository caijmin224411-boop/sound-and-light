# -*- coding: utf-8 -*-
from pathlib import Path
from shutil import copy2

from docx import Document


SOURCE = Path(r"D:\documents\xwechat\xwechat_files\wxid_7v7rttt74gpt11_8f59\msg\file\2026-05\baogao.docx")
OUTPUT = SOURCE.with_name(SOURCE.stem + "_codex.docx")
BACKUP = SOURCE.with_name(SOURCE.stem + "_backup_before_codex.docx")


def main() -> None:
    if not BACKUP.exists():
        copy2(SOURCE, BACKUP)

    doc = Document(SOURCE)

    replacements = {
        29: "系统软件层设计了多级菜单与状态机（包含SWITCH、AI、VOCAL三大模式），实现了TFT可视化控制与三按键快捷交互。在SWITCH模式下，MANU保留三档手动亮度和四色切换，AUTO通过光敏传感器采集环境光，并结合自动校准范围与对数映射算法实现较平滑的连续亮度调节；在VOCAL模式下，程序引入ArduinoFFT库对麦克风信号进行快速傅里叶变换，提取8个频段的能量特征，并以8×8 LED矩阵显示彩虹频谱柱和固定步长下落效果。此外，AI模式目前实现为串口命令桥接界面，可接收外部命令触发开关灯、模式切换、颜色和亮度调整，为后续语音命令或其他上位机控制预留接口。",
        105: "系统软件主要实现四类功能：一是可视化的多级菜单交互，利用旋转编码器与K1/K2/K3按键实现模式切换与参数设定；二是智能光电自适应，将ADC采集的环境光数据经过平滑滤波、自动校准和对数映射后转换为LED亮度；三是频谱分析与氛围律动，基于FFT算法将时域声音信号转换为8段频域能量柱；四是参数记忆与软开关管理，利用ESP32 Preferences保存亮度档位、颜色、模式、光敏校准范围和VOCAL灵敏度。系统在主循环（loop）中处理串口命令、按键状态、编码器输入、光敏采样、菜单状态机与灯光刷新。",
        108: "传统线性调光会导致人眼视觉感知不均。在AUTO模式下，程序读取滤波后的光敏ADC值，并不再固定使用单一阈值，而是维护lightCalMin与lightCalMax作为当前环境下的动态校准范围；用户也可在AUTO模式下长按K2重置校准中心。随后程序利用对数函数进行非线性映射，计算符合视觉感知的亮度输出：",
        109: "Brightness = 20 + 220 × (log(ADC) - log(lightCalMin)) / (log(lightCalMax) - log(lightCalMin))，并将结果约束在20~240之间。",
        110: "当前程序实现为ADC值越接近校准下限，LED输出越低；ADC值越接近校准上限，LED输出越高。这样既能减少突变闪烁，也便于根据实际光敏电路方向适配“环境光越亮，LED越亮”的效果。",
        113: "在VOCAL模式下，以4000Hz采样率捕获64个音频样本，先进行直流偏置跟踪与噪声门限过滤，再经过FFT直流移除与汉明窗（Hamming Window）加窗处理，调用ArduinoFFT进行频域分析。",
        114: "频段划分：4000Hz / 64点采样下，每个FFT bin约为62.5Hz。程序将有效频谱划分为8个频段，对应LED矩阵的8列，从左到右表达低频到高频的能量变化。",
        115: "能量缩放：每个频段采用均方根方式计算能量，并设置独立增益，高频段增益略高以补偿麦克风与小型扬声器环境下高频不明显的问题；VOCAL模式下K3短按可在LOW/MID/HIGH三档灵敏度之间切换。",
        116: "显示效果：当前版本保留参考频谱程序的彩虹柱状视觉效果。每列音量上升时立即更新，下降时通过vocalVolume按固定步长递减，形成类似频谱柱缓慢回落的动态效果；实际点亮时仍通过matrixIndex()适配本项目8×8灯板的物理排布。",
        120: "上电后初始化ESP32外设、TFT显示屏、NeoPixel矩阵、ADC采样配置，并从Preferences读取上次保存的颜色、亮度、模式、光敏校准范围和VOCAL灵敏度。",
        122: "若进入SWITCH，分级选择【MANU手动 / AUTO自动】。MANU模式下K2短按切换三档亮度、K3短按切换红/绿/蓝/白；AUTO模式下长按K2可重置光敏校准范围。",
        123: "若进入VOCAL，以45ms左右的周期进行麦克风采样、FFT计算与8列频谱刷新，并在屏幕同步展示Sound、Low/Hi、LuxADC与Sens灵敏度信息。",
        124: "按键快捷逻辑中，K1长按实现软关机/唤醒；K2长按用于MANU/AUTO快速切换或AUTO校准；K3长按用于快速进入VOCAL，已在VOCAL时切换到AI界面。AI界面目前作为串口命令入口，用于接收外部控制命令。",
        141: "通过遮挡/照亮光敏传感器并观察TFT显示的LuxADC、Brightness和LED亮度变化，验证自动校准与对数映射逻辑的有效性。",
        143: "分析：程序采用“平滑滤波 + 动态校准范围 + 对数映射”的方式，相比简单阈值分档能获得更连续的亮度变化，并减少临界点附近的频繁跳变。",
        146: "通过播放音乐、拍手或语音等声源观察UI与灯光矩阵表现。屏幕能够显示Sound声压级、Low/Hi频段高度、LuxADC与Sens灵敏度；8×8 LED阵列以8列彩虹频谱柱展示低频到高频的动态波动，并通过固定步长下落形成较自然的频谱回落效果。",
        158: "(此处截取部分自动校准对数映射与FFT频谱核心代码以供审查)",
        159: "// 光电自适应自动校准与对数映射核心代码",
        160: "int getAmbientBrightness() {",
        161: "  int val = (int)lightFiltered;",
        162: "  int minVal = lightCalMin;",
        163: "  int maxVal = lightCalMax;",
        164: "  if (val <= minVal) return 20;",
        165: "  if (val >= maxVal) return 240;",
        166: "  float ratio = (log((float)val) - log((float)minVal)) / (log((float)maxVal) - log((float)minVal));",
        167: "  float brightness = 20.0f + (220.0f * ratio);",
        168: "  return constrain((int)brightness, 20, 240);",
        169: "}",
    }

    for idx, text in replacements.items():
        if idx < len(doc.paragraphs):
            doc.paragraphs[idx].text = text

    for table_index in [0, 1]:
        if table_index >= len(doc.tables):
            continue
        table = doc.tables[table_index]
        if len(table.rows) < 4 or len(table.columns) < 4:
            continue
        table.cell(1, 1).text = "旋转编码器顺/逆时针"
        table.cell(1, 2).text = "光标在SWITCH/AI/VOCAL间滚动"
        table.cell(1, 3).text = "成功，选中高亮条随编码器移动"
        table.cell(2, 1).text = "短按K1"
        table.cell(2, 2).text = "确认选择/返回上级界面，蜂鸣器反馈"
        table.cell(2, 3).text = "成功，菜单、子菜单与模式页切换正常"
        table.cell(3, 0).text = "快捷按键"
        table.cell(3, 1).text = "K1长按、K2长按、K3短按/长按"
        table.cell(3, 2).text = "软关机/唤醒、MANU/AUTO切换或校准、颜色/灵敏度/模式快捷切换"
        table.cell(3, 3).text = "程序已实现，待实机逐项复测"

    if len(doc.tables) > 2:
        table = doc.tables[2]
        if len(table.rows) >= 4 and len(table.columns) >= 5:
            table.cell(0, 1).text = "光照输入(模拟)"
            table.cell(0, 2).text = "传感器ADC区间"
            table.cell(0, 3).text = "系统输出Brightness值"
            table.cell(1, 2).text = "接近校准下限 lightCalMin"
            table.cell(1, 3).text = "20 (下限约束)"
            table.cell(2, 2).text = "校准范围中段"
            table.cell(2, 3).text = "约为中间亮度"
            table.cell(3, 2).text = "接近校准上限 lightCalMax"
            table.cell(3, 3).text = "240 (上限约束)"

    doc.save(OUTPUT)
    print(f"SAVED {OUTPUT}")
    print(f"BACKUP {BACKUP}")


if __name__ == "__main__":
    main()
