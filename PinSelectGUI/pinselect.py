#!/usr/bin/env python3
"""配置板型、引脚与编译时间戳，只保存 userconfig.cmake，不启动编译。"""

from dataclasses import dataclass, replace
from pathlib import Path
import re
import tempfile
import tkinter as tk
from tkinter import messagebox, ttk


PROJECT_DIR = Path(__file__).resolve().parent.parent
CONFIG_FILE = PROJECT_DIR / "userconfig.cmake"
BOARD_DIR = PROJECT_DIR / "BSP" / "boardtype"
SIGNALS = ("TCK", "TMS", "TDI", "TDO")
PINS = tuple(f"PA{index}" for index in range(8))
PRESET_NAMES = ("20PINOUT", "22PINOUT", "SCREENSHOW20PINOUT")
UART_LABELS = {
    "PA23": "PA2 / TX、PA3 / RX",
    "PB67": "PB6 / TX、PB7 / RX",
    "DISABLED": "禁用 UART",
}
BASE_KEYS = {"USER_CONFIG_VERSION", "USER_BOARD_MODE"}
OPTION_KEYS = {"USER_USB_SERIAL_TIMESTAMP", "USER_SPI_UART_SCREEN", "USER_RUN_LED_ENABLE"}
CUSTOM_KEYS = {*(f"USER_JTAG_{signal}" for signal in SIGNALS), "USER_UART_MODE"}


@dataclass(frozen=True)
class PinConfig:
    mode: str
    pins: tuple[str, ...]
    uart: str
    timestamp: bool = True
    screen: bool = False
    led: bool = False
    has_led: bool = False


def validate(config: PinConfig) -> None:
    if config.mode not in (*PRESET_NAMES, "CUSTOM"):
        raise ValueError("板型必须是 " + "、".join((*PRESET_NAMES, "CUSTOM")) + "。")
    if len(config.pins) != 4 or any(pin not in PINS for pin in config.pins):
        raise ValueError("四个 JTAG 信号都必须选择 PA0～PA7。")
    owners: dict[str, str] = {}
    for signal, pin in zip(SIGNALS, config.pins):
        if pin in owners:
            raise ValueError(f"{pin} 同时分配给 {owners[pin]} 和 {signal}，请选择不同引脚。")
        owners[pin] = signal
    if config.uart not in UART_LABELS:
        raise ValueError("UART 必须选择 PA2/PA3、PB6/PB7 或禁用。")
    if config.uart == "PA23":
        conflicts = [f"{owners[pin]}={pin}" for pin in ("PA2", "PA3") if pin in owners]
        if conflicts:
            raise ValueError("UART 占用 PA2/PA3，与 JTAG 冲突：" + "、".join(conflicts))
    if config.led and not config.has_led:
        raise ValueError("当前板型没有可配置的指示灯。")


def load_presets(board_dir: Path) -> dict[str, PinConfig]:
    """直接读取板型头；GUI 不维护另一套预设引脚数值。"""
    presets = {}
    for name in PRESET_NAMES:
        source = (board_dir / f"{name.lower()}.h").read_text(encoding="utf-8")
        for port in ("OUTPUT", "TDO"):
            if not re.search(rf"^#define\s+BOARD_JTAG_{port}_PORT\s+GPIOA\s*$", source, re.M):
                raise ValueError(f"{name} 的 JTAG 端口不在当前界面支持的 GPIOA 范围内。")
        pins = []
        for signal in SIGNALS:
            match = re.search(rf"^#define\s+BOARD_JTAG_{signal}_PIN\s+\(([0-7])U\)", source, re.M)
            if not match:
                raise ValueError(f"{name} 缺少 PA0～PA7 范围内的 {signal} 定义。")
            pins.append(f"PA{match[1]}")
        route = re.search(r'^#include\s+"Ch32V203Usart[12](Pa23|Pb67)\.h"', source, re.M)
        if not route:
            raise ValueError(f"{name} 缺少支持的 UART 路由定义。")
        defaults = {
            feature: bool(re.search(rf"^#define\s+BOARD_DEFAULT_{macro}\s+\(1U\)", source, re.M))
            for feature, macro in (("screen", "SPI_UART_SCREEN"), ("led", "RUN_LED_ENABLE"))
        }
        has_led = bool(re.search(r"^#define\s+BOARD_HAS_RUN_LED\s+\(1U\)", source, re.M))
        config = PinConfig(name, tuple(pins), route[1].upper(), has_led=has_led, **defaults)
        validate(config)
        presets[name] = config
    return presets


def read_config(path: Path, presets: dict[str, PinConfig]) -> PinConfig:
    values = {}
    for number, line in enumerate(path.read_text(encoding="utf-8-sig").splitlines(), 1):
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        match = re.fullmatch(r'set\(([A-Z_]+)[ \t]+"([A-Za-z0-9_]+)"\)', line)
        if not match:
            raise ValueError(f"配置第 {number} 行格式错误。")
        key, value = match.groups()
        if key not in BASE_KEYS | CUSTOM_KEYS | OPTION_KEYS or key in values:
            raise ValueError(f"配置键未知或重复：{key}")
        values[key] = value
    if values.get("USER_CONFIG_VERSION") != "1":
        raise ValueError("配置缺少 USER_CONFIG_VERSION，或版本不是 1。")
    timestamp = values.get("USER_USB_SERIAL_TIMESTAMP", "ON")
    if timestamp not in ("ON", "OFF"):
        raise ValueError("时间戳开关必须是 ON 或 OFF。")
    for key in ("USER_SPI_UART_SCREEN", "USER_RUN_LED_ENABLE"):
        if key in values and values[key] not in ("ON", "OFF"):
            raise ValueError(f"{key} 必须是 ON 或 OFF。")
    mode = values.get("USER_BOARD_MODE")
    if mode in presets:
        if CUSTOM_KEYS & values.keys():
            raise ValueError("预设不能覆盖单独引脚，需要修改时请选择自定义。")
        config = replace(presets[mode], timestamp=timestamp == "ON",
                         screen=values.get("USER_SPI_UART_SCREEN", "ON" if presets[mode].screen else "OFF") == "ON",
                         led=values.get("USER_RUN_LED_ENABLE", "ON" if presets[mode].led else "OFF") == "ON")
        validate(config)
        return config
    if mode != "CUSTOM":
        raise ValueError("配置缺少有效的 USER_BOARD_MODE。")
    missing = (BASE_KEYS | CUSTOM_KEYS) - values.keys()
    if missing:
        raise ValueError("配置缺少：" + "、".join(sorted(missing)))
    config = PinConfig(mode, tuple(values[f"USER_JTAG_{signal}"] for signal in SIGNALS),
                       values["USER_UART_MODE"], timestamp == "ON",
                       values.get("USER_SPI_UART_SCREEN", "OFF") == "ON",
                       values.get("USER_RUN_LED_ENABLE", "OFF") == "ON")
    validate(config)
    return config


def save_config(path: Path, config: PinConfig) -> None:
    validate(config)
    values = {"USER_CONFIG_VERSION": "1", "USER_BOARD_MODE": config.mode}
    values["USER_USB_SERIAL_TIMESTAMP"] = "ON" if config.timestamp else "OFF"
    values["USER_SPI_UART_SCREEN"] = "ON" if config.screen else "OFF"
    values["USER_RUN_LED_ENABLE"] = "ON" if config.led else "OFF"
    if config.mode == "CUSTOM":
        values.update({f"USER_JTAG_{signal}": pin for signal, pin in zip(SIGNALS, config.pins)})
        values["USER_UART_MODE"] = config.uart
    content = "# 由 PinSelectGUI 保存；USB 串号由 CMake 按时间戳开关在编译时生成。\n"
    content += "\n".join(f'set({key} "{value}")' for key, value in values.items()) + "\n"
    # 同目录原子替换，CMake 不会读到保存一半的配置。
    temporary = None
    try:
        with tempfile.NamedTemporaryFile(mode="w", encoding="utf-8", newline="\n",
                                         dir=path.parent, prefix=".userconfig-", suffix=".tmp",
                                         delete=False) as stream:
            temporary = Path(stream.name)
            stream.write(content)
        temporary.replace(path)
    finally:
        if temporary is not None and temporary.exists():
            temporary.unlink()


def hardware_summary(config: PinConfig, board_dir: Path) -> str:
    """从实际头文件读取屏幕/灯脚，预览不另存第二套接线表。"""
    source = (board_dir.parent / "SPI" / "ScreenBuffer.h").read_text(encoding="utf-8")
    if config.mode in PRESET_NAMES:
        source += "\n" + (board_dir / f"{config.mode.lower()}.h").read_text(encoding="utf-8")
    parts = []
    for signal in ("SCK", "MOSI", "CS", "DC", "RST"):
        ports = re.findall(rf"^#define\s+SPI_UART_SCREEN_{signal}_PORT\s+GPIO([A-Z])\b", source, re.M)
        pins = re.findall(rf"^#define\s+SPI_UART_SCREEN_{signal}_PIN\s+\(?([0-9]+)U", source, re.M)
        if ports and pins:
            parts.append(f"{signal}=P{ports[-1]}{pins[-1]}")
    summary = "屏幕接线：" + "  ".join(parts)
    if config.has_led:
        port = re.search(r"^#define\s+BOARD_RUN_LED_PORT\s+GPIO([A-Z])\b", source, re.M)
        pin = re.search(r"^#define\s+BOARD_RUN_LED_PIN_NUMBER\s+\(([0-9]+)U\)", source, re.M)
        active = re.search(r"^#define\s+BOARD_RUN_LED_ACTIVE_LEVEL\s+LED_ACTIVE_(HIGH|LOW)", source, re.M)
        if port and pin and active:
            summary += f"\n灯：P{port[1]}{pin[1]}，{'高' if active[1] == 'HIGH' else '低'}电平点亮"
        pulse = re.search(r"^#define\s+BOARD_UART_RX_LED_HOOK\s+\(1U\)", source, re.M)
        summary += "，UART 接收后亮 0.5 秒" if pulse else "，周期心跳"
    return summary


class PinSelectApp:
    def __init__(self, root: tk.Tk, config_file: Path = CONFIG_FILE,
                 board_dir: Path = BOARD_DIR):
        self.root = root
        self.config_file = config_file
        self.board_dir = board_dir
        self.presets = load_presets(board_dir)
        initial = self.presets["20PINOUT"]
        load_error = None
        if config_file.exists():
            try:
                initial = read_config(config_file, self.presets)
            except (OSError, ValueError) as error:
                load_error = str(error)
        self.mode = tk.StringVar(root, initial.mode)
        self.pins = {signal: tk.StringVar(root, pin) for signal, pin in zip(SIGNALS, initial.pins)}
        self.uart = tk.StringVar(root, UART_LABELS[initial.uart])
        self.timestamp = tk.BooleanVar(root, initial.timestamp)
        self.screen = tk.BooleanVar(root, initial.screen)
        self.led = tk.BooleanVar(root, initial.led)
        self.summary = tk.StringVar(root)
        self.status = tk.StringVar(root)
        self._build_widgets()
        self._select_mode(reset_features=False)
        if load_error:
            self.status.set("读取配置失败；选择配置后可重新保存。")
            messagebox.showerror("无法读取已有配置", load_error, parent=root)
        elif config_file.exists():
            self.status.set("已读取上次保存的配置。")
        else:
            self.status.set("首次使用：默认 20PINOUT，点击保存后生效。")

    def _build_widgets(self) -> None:
        self.root.title("CH32 引脚配置")
        self.root.minsize(740, 520)
        self.root.columnconfigure(0, weight=1)
        self.root.rowconfigure(0, weight=1)
        panel = ttk.Frame(self.root, padding=20)
        panel.grid(sticky="nsew")
        panel.columnconfigure(0, weight=1)
        ttk.Label(panel, text="选择板型", font=("", 16, "bold")).grid(sticky="w")
        ttk.Label(panel, text="使用现有预设，或展开自定义引脚。保存后再通过 CMake 编译。").grid(sticky="w", pady=(6, 16))
        choices = ttk.Frame(panel)
        choices.grid(sticky="w")
        for column, value in enumerate((*PRESET_NAMES, "CUSTOM")):
            label = "自定义" if value == "CUSTOM" else value
            ttk.Radiobutton(choices, text=label, value=value, variable=self.mode,
                            command=self._select_mode).grid(row=0, column=column, padx=(0, 24))
        self.custom = ttk.LabelFrame(panel, text="自定义引脚", padding=12)
        self.custom.grid(row=3, column=0, sticky="ew", pady=(16, 0))
        self.custom.columnconfigure(1, weight=1)
        for row, signal in enumerate(SIGNALS):
            ttk.Label(self.custom, text=signal).grid(row=row, column=0, sticky="w", padx=(0, 16), pady=3)
            box = ttk.Combobox(self.custom, values=PINS, textvariable=self.pins[signal], state="readonly", width=12)
            box.grid(row=row, column=1, sticky="w", pady=3)
            box.bind("<<ComboboxSelected>>", self._refresh)
        ttk.Label(self.custom, text="UART").grid(row=4, column=0, sticky="w", pady=3)
        uart_box = ttk.Combobox(self.custom, values=tuple(UART_LABELS.values()),
                               textvariable=self.uart, state="readonly", width=30)
        uart_box.grid(row=4, column=1, sticky="w", pady=3)
        uart_box.bind("<<ComboboxSelected>>", self._refresh)
        build_options = ttk.LabelFrame(panel, text="编译选项", padding=12)
        build_options.grid(row=4, column=0, sticky="ew", pady=(16, 0))
        ttk.Checkbutton(build_options, text="编译时在 USB 串号中加入时间戳（UTC）",
                        variable=self.timestamp, command=self._refresh).grid(sticky="w")
        ttk.Label(build_options, text="关闭后使用固定 USB 串号，重新编译不会改变串号。").grid(sticky="w", pady=(6, 0))
        self.screen_check = ttk.Checkbutton(build_options, text="屏幕显示 FPGA 发来的 UART 日志（SPI_UART_SCREEN）",
                                           variable=self.screen, command=self._refresh)
        self.screen_check.grid(sticky="w", pady=(10, 0))
        self.led_check = ttk.Checkbutton(build_options, text="启用板载指示灯",
                                        variable=self.led, command=self._refresh)
        self.led_check.grid(sticky="w", pady=(6, 0))
        ttk.Label(build_options, text="屏幕板：UART 收到数据后亮灯 0.5 秒；屏幕需要启用 UART。").grid(sticky="w", pady=(6, 0))
        preview = ttk.LabelFrame(panel, text="将保存的配置", padding=12)
        preview.grid(row=5, column=0, sticky="ew", pady=16)
        ttk.Label(preview, textvariable=self.summary, justify="left").grid(sticky="w")
        ttk.Label(panel, textvariable=self.status, wraplength=600).grid(row=6, column=0, sticky="w")
        ttk.Label(panel, text=f"配置文件：{self.config_file}", wraplength=600).grid(row=7, column=0, sticky="w", pady=(8, 16))
        buttons = ttk.Frame(panel)
        buttons.grid(row=8, column=0, sticky="e")
        self.save_button = ttk.Button(buttons, text="保存配置", command=self._save)
        self.save_button.grid(row=0, column=0, padx=(0, 8))
        ttk.Button(buttons, text="关闭", command=self.root.destroy).grid(row=0, column=1)

    def _select_mode(self, reset_features: bool = True) -> None:
        if self.mode.get() in self.presets:
            preset = self.presets[self.mode.get()]
            for signal, pin in zip(SIGNALS, preset.pins):
                self.pins[signal].set(pin)
            self.uart.set(UART_LABELS[preset.uart])
            if reset_features:
                self.screen.set(preset.screen)
                self.led.set(preset.led)
            self.custom.grid_remove()
        else:
            self.led.set(False)
            self.custom.grid()
        self._refresh()

    def _current_config(self) -> PinConfig:
        if self.mode.get() in self.presets:
            return replace(self.presets[self.mode.get()], timestamp=self.timestamp.get(),
                           screen=self.screen.get(), led=self.led.get())
        uart = next((key for key, label in UART_LABELS.items() if label == self.uart.get()), "")
        return PinConfig(self.mode.get(), tuple(self.pins[signal].get() for signal in SIGNALS),
                         uart, self.timestamp.get(), self.screen.get(), self.led.get())

    def _refresh(self, _event=None) -> None:
        config = self._current_config()
        self.screen_check.state(["disabled" if config.uart == "DISABLED" else "!disabled"])
        self.led_check.state(["!disabled" if config.has_led else "disabled"])
        screen_enabled = config.screen and config.uart != "DISABLED"
        self.summary.set("    ".join(f"{signal}: {pin}" for signal, pin in zip(SIGNALS, config.pins))
                         + f"\nUART: {UART_LABELS.get(config.uart, '未选择')}"
                         + "\nUSB: PA11 / PA12；UART 线编码: 115200 8N1"
                         + f"\nUSB 串号时间戳：{'开启' if config.timestamp else '关闭（固定串号）'}"
                         + f"\n屏幕：{'开启' if screen_enabled else '关闭'}；指示灯：{'开启' if config.led else '关闭'}"
                         + "\n" + hardware_summary(config, self.board_dir))
        try:
            validate(config)
        except ValueError as error:
            self.status.set(str(error))
            self.save_button.state(["disabled"])
        else:
            self.status.set("配置有效，点击保存后生效。")
            self.save_button.state(["!disabled"])

    def _save(self) -> None:
        try:
            save_config(self.config_file, self._current_config())
        except (OSError, ValueError) as error:
            messagebox.showerror("保存失败", str(error), parent=self.root)
            return
        self.status.set("配置已保存。可以关闭窗口，使用 CMake 编译。")


def main() -> None:
    root = tk.Tk()
    try:
        PinSelectApp(root)
    except (OSError, ValueError) as error:
        root.withdraw()
        messagebox.showerror("无法加载板型", str(error), parent=root)
        root.destroy()
        return
    root.mainloop()


if __name__ == "__main__":
    main()
