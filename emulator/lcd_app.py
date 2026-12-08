"""Desktop 128x64 framebuffer viewer for the original firmware in Renode."""

import base64
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from subprocess import CalledProcessError
import tkinter as tk
from tkinter import filedialog, ttk

from emulator.lcd_session import LcdSession
from tools.render_lcd import HEIGHT, WIDTH, render


PANEL_KEYS = (
    ("Режим (F1)", "F1", 3, 6),
    ("Меню (F2)", "F2", 3, 5),
    ("Переход λ (F3)", "F3", 2, 6),
    ("Ноль (F4)", "F4", 2, 5),
    ("Печать / удалить (F5)", "F5", 3, 4),
    ("Ввод / старт", "Return", 1, 4),
    ("Отмена / стоп", "Escape", 2, 4),
    ("▲", "Up", 1, 6),
    ("▼", "Down", 1, 5),
)


class LcdWindow:
    def __init__(self, root):
        self.root = root
        self.executor = ThreadPoolExecutor(max_workers=1)
        self.session = None
        self.frame = None
        self.photo = None
        self.painted = None
        self.future = None
        self.pending = None
        self.background = False
        self.frame_due = True
        self.closing = False
        self.status = tk.StringVar(value="Запуск Renode…")
        self.running = tk.BooleanVar(value=True)
        self.scale = tk.StringVar(value="5")
        self.adc_value = tk.StringVar(value="16000")
        self.uart_line = tk.StringVar()
        self.matrix_row = tk.StringVar(value="3")
        self.matrix_bit = tk.StringVar(value="6")

        root.title("ПЭ-5400УФ · Renode LCD")
        root.minsize(720, 640)
        root.configure(bg="#16292e")
        root.columnconfigure(0, weight=1)
        root.rowconfigure(1, weight=1)
        root.protocol("WM_DELETE_WINDOW", self.close)

        bar = ttk.Frame(root, padding=(14, 10))
        bar.grid(row=0, column=0, sticky="ew")
        ttk.Label(bar, text="LCD 128 × 64", font=("Segoe UI Semibold", 15)).pack(side="left")
        ttk.Label(bar, text="Оригинальная прошивка · Renode").pack(side="left", padx=12)
        zoom = ttk.Combobox(bar, values=("3", "4", "5", "6"), width=4, state="readonly", textvariable=self.scale)
        zoom.pack(side="right")
        zoom.bind("<<ComboboxSelected>>", lambda _event: self.draw())
        ttk.Label(bar, text="Масштаб").pack(side="right", padx=7)

        self.display = tk.Label(root, bg="#16292e", padx=12, pady=12)
        self.display.grid(row=1, column=0, sticky="nsew")

        controls = ttk.Frame(root, padding=(14, 8))
        controls.grid(row=2, column=0, sticky="ew")
        self.buttons = []
        self.boot_button = self.button(controls, "Завершить запуск", lambda: self.execute("boot"))
        self.button(controls, "Сброс", lambda: self.execute("reset"))
        ttk.Checkbutton(controls, text="Время", variable=self.running).pack(side="left", padx=8)
        self.button(controls, "Снимок PNG", self.save)

        keypad = ttk.Frame(root, padding=(14, 3))
        keypad.grid(row=3, column=0, sticky="ew")
        main_keys = ttk.Frame(keypad)
        main_keys.pack(anchor="w", pady=(0, 4))
        navigation = ttk.Frame(keypad)
        navigation.pack(anchor="w")
        for index, (label, shortcut, row, bit) in enumerate(PANEL_KEYS):
            self.button(main_keys if index < 5 else navigation, label,
                        lambda r=row, b=bit: self.execute("key", r, b))
            root.bind(f"<{shortcut}>", lambda event, r=row, b=bit: self.shortcut(event, r, b))

        inputs = ttk.Frame(root, padding=(14, 3))
        inputs.grid(row=4, column=0, sticky="ew")
        ttk.Label(inputs, text="АЦП").pack(side="left")
        adc = ttk.Entry(inputs, textvariable=self.adc_value, width=8)
        adc.pack(side="left", padx=5)
        adc.bind("<Return>", lambda _event: self.apply_adc())
        self.button(inputs, "Применить", self.apply_adc)
        ttk.Label(inputs, text="Матрица: строка / бит").pack(side="left", padx=(12, 5))
        for value, choices in ((self.matrix_row, ("0", "1", "2", "3")), (self.matrix_bit, ("4", "5", "6", "7"))):
            ttk.Combobox(inputs, textvariable=value, values=choices, width=3, state="readonly").pack(side="left")
        self.button(inputs, "Нажать", lambda: self.execute("key", int(self.matrix_row.get()), int(self.matrix_bit.get())))

        serial = ttk.Frame(root, padding=(14, 5))
        serial.grid(row=5, column=0, sticky="ew")
        ttk.Label(serial, text="UART").pack(side="left")
        uart = ttk.Entry(serial, textvariable=self.uart_line, width=22)
        uart.pack(side="left", padx=5)
        uart.bind("<Return>", lambda _event: self.send_uart())
        self.button(serial, "Отправить", self.send_uart)
        self.output = tk.Text(serial, height=3, width=42, font=("Consolas", 10), state="disabled", wrap="word")
        self.output.pack(side="left", padx=(8, 0), fill="x", expand=True)
        ttk.Label(root, textvariable=self.status, padding=(14, 7), wraplength=680).grid(
            row=6, column=0, sticky="ew")
        self.submit(LcdSession)
        self.poll()

    def button(self, parent, text, action):
        button = ttk.Button(parent, text=text, command=action)
        button.pack(side="left", padx=(0, 5))
        self.buttons.append(button)
        return button

    def shortcut(self, event, row, bit):
        if event.keysym in ("Up", "Down", "Return", "Escape"):
            if event.widget.winfo_class() in ("TEntry", "TCombobox", "Text"):
                return None
        self.execute("key", row, bit)
        return "break"

    def set_buttons(self, ready):
        for button in self.buttons:
            button.configure(state="normal" if ready else "disabled")
        if ready and self.frame and self.frame.ready:
            self.boot_button.configure(state="disabled")

    def submit(self, action, *args, background=False):
        self.background = background
        self.future = self.executor.submit(action, *args)
        if not background:
            self.set_buttons(False)

    def execute(self, name, *args):
        if self.session is None or self.closing:
            return
        if self.future is not None:
            if self.background and self.pending is None:
                self.pending = name, args
                self.set_buttons(False)
            return
        if name == "boot":
            self.status.set("Выполняется штатная самодиагностика…")
        self.submit(getattr(self.session, name), *args)

    def apply_adc(self):
        try:
            value = int(self.adc_value.get())
        except ValueError:
            self.status.set("Введите целый отсчёт АЦП от 0 до 65535.")
            return
        self.execute("adc", value)

    def send_uart(self):
        self.execute("uart", self.uart_line.get())

    def poll(self):
        if self.future is not None and self.future.done():
            future, self.future = self.future, None
            try:
                result = future.result()
                if self.session is None:
                    self.session = result
                else:
                    self.frame = result
                    self.display_frame(result)
            except (OSError, RuntimeError, ValueError, CalledProcessError, SystemExit) as exc:
                self.status.set(str(exc).strip().split("\n", 1)[0])
                self.running.set(False)
                self.pending = None
            else:
                if self.pending is not None and not self.closing:
                    name, args = self.pending
                    self.pending = None
                    self.execute(name, *args)
            if self.future is None and not self.closing:
                self.set_buttons(self.session is not None)
        if self.closing and self.future is None:
            if self.session is not None:
                self.session.close()
            self.executor.shutdown()
            self.root.destroy()
            return
        self.root.after(25, self.poll)
        if (not self.closing and self.session is not None and self.future is None
                and self.running.get() and self.frame_due):
            self.submit(self.session.tick, background=True)
            self.frame_due = False
            self.root.after(120, self.allow_frame)

    def allow_frame(self):
        self.frame_due = True

    def display_frame(self, frame):
        self.draw()
        if frame.uart:
            self.output.configure(state="normal")
            self.output.insert("end", frame.uart.decode("ascii", errors="backslashreplace"))
            self.output.see("end")
            self.output.configure(state="disabled")
        mode = "TACF"[frame.mode] if 0 <= frame.mode < 4 else "?"
        self.status.set(f"Основной цикл · режим {mode}" if frame.ready else "Выполняется загрузка прошивки.")

    def draw(self):
        if self.frame is None:
            return
        scale = int(self.scale.get())
        paint = self.frame.pixels, scale
        if paint == self.painted:
            return
        data = base64.b64encode(render(*paint)).decode("ascii")
        photo = tk.PhotoImage(data=data, format="png")
        if (photo.width(), photo.height()) != (WIDTH * scale, HEIGHT * scale):
            raise RuntimeError("Unexpected LCD widget geometry")
        self.root.minsize(max(720, photo.width() + 28), 640)
        self.display.configure(image=photo)
        self.photo = photo
        self.painted = paint

    def save(self):
        if self.frame is None:
            return
        filename = filedialog.asksaveasfilename(parent=self.root, defaultextension=".png",
                                               filetypes=(("PNG", "*.png"),))
        if filename:
            try:
                Path(filename).write_bytes(render(self.frame.pixels, scale=1))
            except OSError as exc:
                self.status.set(f"Снимок не сохранён: {exc}")

    def close(self):
        self.closing = True
        self.running.set(False)
        self.set_buttons(False)


def main():
    root = tk.Tk()
    LcdWindow(root)
    root.mainloop()
