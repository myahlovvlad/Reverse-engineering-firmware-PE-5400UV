"""Desktop front panel for the PE-5400UV C twin."""

import argparse
from contextlib import nullcontext
import csv
from pathlib import Path
import tkinter as tk
from tkinter import filedialog, messagebox, ttk

from firmware_reconstruction.panel import Key, Mode, Panel, Screen, Status
from firmware_reconstruction.serial_port import BAD_ARGUMENT, CommandLines, command_bytes, open_port, write_bytes
from tools.build_c import BUILD


INK = "#e7f1ef"
QUIET = "#a4bbb8"
DISPLAY = "#102a2d"
BACKGROUND = "#193638"
ACTION = "#b8e5ab"
# Основные надписи панели. Подписи кнопок и заголовки полей объявлены рядом с виджетами.
UNITS = {Mode.T: "%T", Mode.A: "A", Mode.C: "конц.", Mode.F: "конц."}
NAMES = {Mode.T: "Пропускание", Mode.A: "Оптическая плотность", Mode.C: "По стандартам", Mode.F: "По коэффициентам"}
MENUS = {
    Screen.SERVICE: ("Снять темновой отсчёт", "Переключить галогенную лампу", "Переключить УФ-лампу"),
    Screen.C_MENU: ("Создать градуировку", "Загрузить градуировку", "Удалить градуировку"),
    Screen.F_MENU: ("Изменить коэффициент K", "Изменить коэффициент B", "Перейти к измерениям"),
    Screen.RESULTS_MENU: ("Экспортировать CSV", "Удалить последнюю строку", "Очистить таблицу"),
}
ENTRY_SCREENS = {Screen.WAVELENGTH, Screen.STANDARD_COUNT, Screen.STANDARD, Screen.COEFFICIENT}
STATUS_TEXT = {
    Status.ZEROED: "Опорный отсчёт записан",
    Status.DARK_RECORDED: "Темновой отсчёт записан",
    Status.REFERENCE_REQUIRED: "Подайте опорный отсчёт выше темнового и нажмите «Ноль».",
    Status.ARGUMENT_ERROR: "Проверьте введённое значение.",
    Status.CURVE_ERROR: "Градуировка отклонена. Стандартам нужны разные отсчёты и концентрации.",
    Status.NO_CURVE: "Сохранённых градуировок пока нет.",
    Status.MEMORY_FULL: "Достигнут предел памяти.",
    Status.SAVED: "Значение сохранено.",
    Status.DELETED: "Запись удалена.",
    Status.WRONG_WAVELENGTH: "Установите длину волны, на которой снята градуировка.",
    Status.INVALID_MEASUREMENT: "Нет измерения для записи. Проверьте опору и результат.",
    Status.RESULT_ADDED: "Измерение добавлено в таблицу.",
    Status.DEVICE_ERROR: "Виртуальный прибор отклонил операцию.",
}


class PanelApp:
    def __init__(self, root: tk.Tk, panel: Panel, settings: Path, com=None):
        self.root = root
        self.panel = panel
        self.settings = settings
        self.com = com
        self.com_lines = CommandLines()
        self.last_saved = panel.export()
        root.title("ПЭ-5400УФ · виртуальная панель")
        root.geometry("1050x810")
        root.minsize(900, 760)
        root.configure(bg=BACKGROUND)

        style = ttk.Style(root)
        style.theme_use("clam")
        style.configure("TButton", font=("Segoe UI", 10), padding=(8, 9),
                        foreground=INK, background="#304e50", borderwidth=0)
        style.map("TButton", background=[("active", "#3b6163")])
        style.configure("Accent.TButton", foreground=DISPLAY, background=ACTION)
        style.map("Accent.TButton", background=[("active", "#d0f2c5")])
        style.configure("TEntry", font=("Segoe UI", 11), padding=6)
        style.configure("Treeview", font=("Segoe UI", 10), rowheight=25)
        style.configure("Treeview.Heading", font=("Segoe UI Semibold", 10))

        header = tk.Frame(root, bg=BACKGROUND, padx=24, pady=13)
        header.pack(fill="x")
        self.label(header, "ПЭ-5400УФ", ("Segoe UI Semibold", 24), bg=BACKGROUND).pack(side="left")
        self.label(header, "Виртуальная панель", ("Segoe UI", 12), fg=QUIET, bg=BACKGROUND).pack(side="right")

        self.display = tk.Frame(root, bg=DISPLAY, padx=23, pady=16, highlightthickness=1, highlightbackground="#456267")
        self.display.pack(fill="both", expand=True, padx=24)
        self.identity = self.label(self.display, "", ("Segoe UI Semibold", 14))
        self.identity.pack(anchor="w")
        self.reading = self.label(self.display, "", ("Consolas", 31), fg=ACTION)
        self.reading.pack(anchor="w")
        self.detail = self.label(self.display, "", ("Segoe UI", 11), fg=QUIET)
        self.detail.pack(anchor="w", pady=(0, 8))
        self.content = tk.Frame(self.display, bg=DISPLAY)
        self.content.pack(fill="both", expand=True)
        self.footer = self.label(self.display, "", ("Segoe UI", 10), fg=QUIET)
        self.footer.pack(anchor="w", pady=(6, 0))

        keypad = tk.Frame(root, bg=BACKGROUND, padx=24, pady=12)
        keypad.pack(fill="x")
        self.mode_buttons = {}
        for column, mode in enumerate(Mode):
            btn = ttk.Button(keypad, text=f"{mode.name}  {NAMES[mode]}",
                             command=lambda chosen=mode: self.select_mode(chosen))
            btn.grid(row=0, column=column * 2, columnspan=2, sticky="ew", padx=(0, 6), pady=(0, 8))
            self.mode_buttons[mode] = btn
        keys = (("Режим", Key.MODE), ("Меню", Key.MENU), ("Длина волны", Key.WAVE), ("Ноль", Key.ZERO),
                ("↑", Key.UP), ("↓", Key.DOWN), ("←", Key.LEFT), ("→", Key.RIGHT))
        for column, (text, key) in enumerate(keys):
            keypad.columnconfigure(column, weight=1)
            ttk.Button(keypad, text=text, command=lambda chosen=key: self.dispatch(chosen)).grid(
                row=1, column=column, sticky="ew", padx=(0, 6))
        for column, text, key in ((0, "Ввод / Старт", Key.ENTER), (2, "Отмена / Стоп", Key.CANCEL),
                                  (4, "Печать / Удалить", Key.PRINT)):
            ttk.Button(keypad, text=text, style="Accent.TButton" if key == Key.ENTER else "TButton",
                       command=lambda chosen=key: self.dispatch(chosen)).grid(
                row=2, column=column, columnspan=2, sticky="ew", padx=(0, 6), pady=(6, 0))
        fixture = ttk.Frame(keypad, padding=(4, 0))
        fixture.grid(row=2, column=6, columnspan=2, sticky="ew", pady=(6, 0))
        ttk.Label(fixture, text="АЦП").pack(side="left", padx=(0, 5))
        self.adc_value = tk.StringVar(value=str(panel.view().adc))
        adc = ttk.Entry(fixture, textvariable=self.adc_value, width=8)
        adc.pack(side="left", fill="x", expand=True)
        adc.bind("<Return>", self.apply_adc)
        ttk.Button(fixture, text="✓", width=3, command=self.apply_adc).pack(side="right", padx=(5, 0))

        terminal = tk.Frame(root, bg=BACKGROUND, padx=24)
        terminal.pack(fill="x", pady=(0, 10))
        self.label(terminal, "Терминал" if com is None else f"Терминал · {com.port}",
                   ("Segoe UI", 10), bg=BACKGROUND).pack(anchor="w")
        self.terminal_output = tk.Text(terminal, height=4, wrap="none", bg=DISPLAY,
                                       fg=INK, font=("Consolas", 10), state="disabled")
        self.terminal_output.pack(fill="x", pady=(4, 6))
        self.terminal_input = ttk.Entry(terminal)
        self.terminal_input.pack(fill="x")
        self.terminal_input.bind("<Return>", self.submit_terminal)

        self.number_entry = None
        self.number = tk.StringVar(root)
        for binding, key in (("F1", Key.MODE), ("F2", Key.MENU), ("F3", Key.WAVE), ("F4", Key.ZERO),
                             ("F5", Key.PRINT), ("Escape", Key.CANCEL), ("Up", Key.UP), ("Down", Key.DOWN),
                             ("Left", Key.LEFT), ("Right", Key.RIGHT), ("Return", Key.ENTER)):
            root.bind(f"<{binding}>", lambda _event, selected=key: self.dispatch(selected))
        self.draw()
        if self.com is not None:
            self.root.after(25, self.poll_com)

    @staticmethod
    def label(parent, text, font, *, fg=INK, bg=DISPLAY):
        return tk.Label(parent, text=text, fg=fg, bg=bg, font=font, anchor="w")

    def select_mode(self, mode):
        self.panel.select_mode(mode)
        self.refresh()
        return "break"

    def dispatch(self, key):
        if key == Key.ENTER and self.panel.view().screen in ENTRY_SCREENS:
            try:
                self.panel.set_number(float(self.number.get().replace(",", ".")))
            except ValueError:
                self.footer.configure(text="Проверьте введённое значение.")
                return "break"
        self.panel.press(key)
        event = self.panel.take_uart()
        if event:
            self.terminal_write(event)
            self.com_write(event)
        if self.panel.view().status == Status.EXPORT_RESULTS:
            self.save_results()
        self.refresh()
        return "break"

    def terminal_write(self, data):
        self.terminal_output.configure(state="normal")
        self.terminal_output.insert("end", data.decode("utf-8", errors="replace").replace("\r", ""))
        lines = int(self.terminal_output.index("end-1c").split(".")[0])
        if lines > 200:
            self.terminal_output.delete("1.0", f"{lines - 199}.0")
        self.terminal_output.see("end")
        self.terminal_output.configure(state="disabled")

    def submit_terminal(self, _event=None):
        line = self.terminal_input.get()
        if not line:
            return "break"
        try:
            data = command_bytes(line)
        except ValueError:
            self.terminal_write(BAD_ARGUMENT)
        else:
            self.terminal_write(self.panel.command(data))
            self.terminal_input.delete(0, "end")
            self.refresh()
        return "break"

    def disconnect_com(self, error):
        port, self.com = self.com, None
        port.close()
        self.terminal_write(f"\nCOM: {error}\n".encode("utf-8"))

    def com_write(self, data):
        if self.com is not None:
            try:
                write_bytes(self.com, data)
            except OSError as error:
                self.disconnect_com(error)

    def poll_com(self):
        if self.com is None:
            return
        try:
            for line in self.com_lines.feed(self.com.read(4096)):
                reply = BAD_ARGUMENT if line is None else self.panel.command(line)
                self.terminal_write(reply)
                self.com_write(reply)
                if self.com is None:
                    break
                self.refresh()
        except OSError as error:
            self.disconnect_com(error)
        if self.com is not None:
            self.root.after(25, self.poll_com)

    def refresh(self):
        problem = None
        current = self.panel.export()
        if current != self.last_saved:
            try:
                self.panel.save(self.settings)
                self.last_saved = current
            except OSError as exc:
                problem = f"Настройки не записаны: {exc}"
        self.draw()
        if problem:
            self.footer.configure(text=problem)

    def apply_adc(self, _event=None):
        try:
            self.panel.adc(int(self.adc_value.get()))
        except ValueError:
            self.footer.configure(text="Отсчёт АЦП должен быть целым числом от 0 до 65535.")
        else:
            self.draw(preserve_entry=True)
        return "break"

    def draw(self, preserve_entry=False):
        view = self.panel.view()
        mode, current = Mode(view.mode), Screen(view.screen)
        self.identity.configure(text=f"{mode.name} · {NAMES[mode]}     λ  {view.wavelength_tenths / 10:.1f} нм")
        value = f"{view.value:.1f}" if mode == Mode.T else f"{view.value:.3f}"
        self.reading.configure(text=f"{value if view.valid else '—'} {UNITS[mode]}")
        self.detail.configure(text=f"A  {view.absorbance:.3f}    ·    T  {view.transmittance:.1f} %"
                              if view.transmittance > 0 else "Запишите опору клавишей «Ноль».")
        self.footer.configure(text=STATUS_TEXT.get(Status(view.status), ""))
        for name, button in self.mode_buttons.items():
            button.configure(style="Accent.TButton" if name == mode else "TButton")
        saved_text = self.number.get()
        for child in self.content.winfo_children():
            child.destroy()
        self.number_entry = None

        if current in MENUS:
            for index, option in enumerate(MENUS[current]):
                prefix = "›  " if index == view.menu_index else "    "
                self.label(self.content, prefix + option, ("Segoe UI", 12),
                           fg=ACTION if index == view.menu_index else INK).pack(anchor="w")
        elif current in ENTRY_SCREENS:
            titles = {
                Screen.WAVELENGTH: "Длина волны, нм",
                Screen.STANDARD_COUNT: "Число стандартов (2–9)",
                Screen.STANDARD: f"Концентрация стандарта {view.standard_index + 1} из {view.standard_count}",
                Screen.COEFFICIENT: f"Коэффициент {'B' if view.menu_index else 'K'}",
            }
            self.label(self.content, titles[current], ("Segoe UI Semibold", 13)).pack(anchor="w")
            self.number.set(saved_text if preserve_entry else f"{view.edit:g}")
            self.number_entry = ttk.Entry(self.content, textvariable=self.number, width=20)
            self.number_entry.pack(anchor="w", pady=(5, 1))
            self.number_entry.focus_set()
            self.number_entry.selection_range(0, "end")
            self.number_entry.bind("<Return>", lambda _event: self.dispatch(Key.ENTER))
        elif current in {Screen.C_LOAD, Screen.C_DELETE, Screen.C_CONFIRM}:
            action = "Подтвердите удаление" if current == Screen.C_CONFIRM else (
                "Выберите градуировку для удаления" if current == Screen.C_DELETE else "Выберите градуировку")
            self.label(self.content, f"{action}  ·  № {view.selected_curve + 1:02d}",
                       ("Segoe UI Semibold", 14)).pack(anchor="w")
            self.label(self.content, f"Сохранённых градуировок: {view.curve_count}",
                       ("Segoe UI", 11), fg=QUIET).pack(anchor="w")
        elif current == Screen.CURVE:
            self.draw_curve(view)
        elif current == Screen.RESULTS:
            self.draw_results()
        elif mode in {Mode.C, Mode.F}:
            self.label(self.content, f"C = {view.slope:.6g} × A {view.intercept:+.6g}",
                       ("Segoe UI Semibold", 14)).pack(anchor="w")

    def draw_curve(self, view):
        self.label(self.content, f"№ {view.active_curve + 1:02d}    C = {view.slope:.6g} × A {view.intercept:+.6g}"
                                 f"    r = {view.correlation:.5f}", ("Segoe UI Semibold", 13)).pack(anchor="w")
        points = self.panel.curve_points(view.active_curve)
        if len(points) < 2:
            return
        canvas = tk.Canvas(self.content, bg=DISPLAY, width=405, height=136, highlightthickness=0)
        canvas.pack(anchor="w", pady=3)
        x_low, x_high = min(point[0] for point in points), max(point[0] for point in points)
        fitted = [x_low * view.slope + view.intercept, x_high * view.slope + view.intercept]
        y_low = min(*(point[1] for point in points), *fitted)
        y_high = max(*(point[1] for point in points), *fitted)

        def position(x, y):
            return (36 + 337 * (x - x_low) / (x_high - x_low),
                    111 - 94 * (y - y_low) / (y_high - y_low))

        canvas.create_line(30, 9, 30, 116, 382, 116, fill=QUIET)
        canvas.create_text(15, 15, text="C", fill=QUIET)
        canvas.create_text(391, 116, text="A", fill=QUIET)
        canvas.create_line(*position(x_low, fitted[0]), *position(x_high, fitted[1]), fill=ACTION, width=2)
        for x, y in points:
            local_x, local_y = position(x, y)
            canvas.create_oval(local_x - 4, local_y - 4, local_x + 4, local_y + 4, fill=INK, outline=ACTION)

    def draw_results(self):
        table = ttk.Treeview(self.content, columns=("mode", "wavelength", "value"), show="headings", height=4)
        for column, title in (("mode", "Режим"), ("wavelength", "λ, нм"), ("value", "Результат")):
            table.heading(column, text=title)
            table.column(column, anchor="center")
        for record in self.panel.records():
            mode = Mode(record.mode)
            table.insert("", "end", values=(mode.name, f"{record.wavelength_tenths / 10:.1f}",
                                            f"{record.value:.6g} {UNITS[mode]}"))
        table.pack(fill="both", expand=True)
        table.yview_moveto(1)

    def save_results(self):
        rows = [(Mode(record.mode).name, record.wavelength_tenths / 10, record.value)
                for record in self.panel.records()]
        view = self.panel.view()
        if not rows and view.valid:
            rows.append((Mode(view.mode).name, view.wavelength_tenths / 10, view.value))
        if not rows:
            return
        destination = filedialog.asksaveasfilename(parent=self.root, defaultextension=".csv",
                                                   filetypes=(("CSV", "*.csv"),))
        if destination:
            try:
                with open(destination, "w", newline="", encoding="utf-8-sig") as handle:
                    writer = csv.writer(handle)
                    writer.writerow(("mode", "wavelength_nm", "value"))
                    writer.writerows(rows)
            except OSError as exc:
                messagebox.showerror("Экспорт CSV", str(exc), parent=self.root)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--settings", type=Path, default=BUILD / "panel_settings.txt")
    parser.add_argument("--com", help="Expose the virtual instrument on a COM port")
    args = parser.parse_args()
    root = tk.Tk()
    try:
        with Panel(args.settings) as panel, (open_port(args.com, timeout=0) if args.com else nullcontext()) as com:
            PanelApp(root, panel, args.settings, com)
            root.mainloop()
    except (OSError, RuntimeError, ValueError) as exc:
        messagebox.showerror("ПЭ-5400УФ", str(exc), parent=root)
        root.destroy()
        raise SystemExit(1) from exc


if __name__ == "__main__":
    main()
