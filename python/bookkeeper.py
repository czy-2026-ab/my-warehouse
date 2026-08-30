#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
窗口式记账系统 —— Python 3 版本
=================================
使用标准库 tkinter 实现，零第三方依赖，开箱即用。
数据以 JSON 格式保存在本脚本同目录下的 ledger.json 中。

运行方式：
    python bookkeeper.py
"""

import os
import json
from datetime import date

import tkinter as tk
from tkinter import ttk, messagebox, filedialog


# 数据文件路径：与脚本位于同一目录，保证随处运行都能找到账本
DATA_FILE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "ledger.json")


class Bookkeeper:
    """记账系统主窗口类"""

    def __init__(self, root: tk.Tk):
        self.root = root
        self.root.title("记账系统 v1.0 (Python)")
        self.root.geometry("780x580")

        # 内存中的账本数据：每个元素是一个 dict 记录
        self.records: list[dict] = []
        # 正在编辑的记录 id；为 None 时表示当前表单处于“新增”状态
        self.editing_id: int | None = None

        self._build_menu()      # 顶部菜单
        self._build_form()      # 输入表单区
        self._build_tree()      # 记录列表
        self._build_summary()   # 统计信息区
        self._load()            # 启动时载入已有账本

    # ------------------------------------------------------------------ #
    # 1. 菜单栏
    # ------------------------------------------------------------------ #
    def _build_menu(self):
        menubar = tk.Menu(self.root)
        file_menu = tk.Menu(menubar, tearoff=0)
        file_menu.add_command(label="导出 CSV...", command=self.export_csv)
        file_menu.add_separator()
        file_menu.add_command(label="退出", command=self.root.quit)
        menubar.add_cascade(label="文件", menu=file_menu)

        help_menu = tk.Menu(menubar, tearoff=0)
        help_menu.add_command(
            label="关于",
            command=lambda: messagebox.showinfo("关于", "窗口式记账系统\nPython + tkinter 实现"),
        )
        menubar.add_cascade(label="帮助", menu=help_menu)
        self.root.config(menu=menubar)

    # ------------------------------------------------------------------ #
    # 2. 输入表单区
    # ------------------------------------------------------------------ #
    def _build_form(self):
        frm = ttk.LabelFrame(self.root, text="记一笔", padding=8)
        frm.pack(fill="x", padx=8, pady=6)

        # 类型：收入 / 支出（下拉选择）
        ttk.Label(frm, text="类型").grid(row=0, column=0, sticky="w")
        self.var_type = tk.StringVar(value="支出")
        ttk.Combobox(
            frm, textvariable=self.var_type, values=["收入", "支出"],
            width=8, state="readonly",
        ).grid(row=0, column=1, padx=4)

        # 金额
        ttk.Label(frm, text="金额").grid(row=0, column=2, sticky="w")
        self.ent_amount = ttk.Entry(frm, width=12)
        self.ent_amount.grid(row=0, column=3, padx=4)

        # 分类（如：餐饮、交通、工资……）
        ttk.Label(frm, text="分类").grid(row=0, column=4, sticky="w")
        self.ent_category = ttk.Entry(frm, width=12)
        self.ent_category.grid(row=0, column=5, padx=4)

        # 日期，默认今天
        ttk.Label(frm, text="日期").grid(row=1, column=0, sticky="w")
        self.ent_date = ttk.Entry(frm, width=12)
        self.ent_date.insert(0, date.today().isoformat())
        self.ent_date.grid(row=1, column=1, padx=4)

        # 备注
        ttk.Label(frm, text="备注").grid(row=1, column=2, sticky="w")
        self.ent_note = ttk.Entry(frm, width=34)
        self.ent_note.grid(row=1, column=3, columnspan=3, padx=4, sticky="ew")

        # 操作按钮
        self.btn_submit = ttk.Button(frm, text="添加", command=self.submit)
        self.btn_submit.grid(row=2, column=0, pady=6)
        ttk.Button(frm, text="编辑选中", command=self.start_edit).grid(row=2, column=1, pady=6)
        ttk.Button(frm, text="删除选中", command=self.delete_selected).grid(row=2, column=2, pady=6)
        ttk.Button(frm, text="清空表单", command=self.reset_form).grid(row=2, column=3, pady=6)

    # ------------------------------------------------------------------ #
    # 3. 记录列表（Treeview）
    # ------------------------------------------------------------------ #
    def _build_tree(self):
        list_frame = ttk.Frame(self.root)
        list_frame.pack(fill="both", expand=True, padx=8, pady=6)

        cols = [
            ("id", 50, "center"),
            ("日期", 100, "center"),
            ("类型", 70, "center"),
            ("分类", 110, "center"),
            ("金额", 110, "e"),
            ("备注", 240, "w"),
        ]
        self.tree = ttk.Treeview(
            list_frame, columns=[c[0] for c in cols], show="headings"
        )
        for key, width, anchor in cols:
            self.tree.heading(key, text=key)
            self.tree.column(key, width=width, anchor=anchor)

        sb = ttk.Scrollbar(list_frame, orient="vertical", command=self.tree.yview)
        self.tree.configure(yscrollcommand=sb.set)
        sb.pack(side="right", fill="y")
        self.tree.pack(side="left", fill="both", expand=True)

        # 双击列表中的某行 -> 直接进入编辑
        self.tree.bind("<Double-1>", lambda _e: self.start_edit())
        # 选中变化 -> 把该行数据回填到表单（方便查看）
        self.tree.bind("<<TreeviewSelect>>", self.on_select)

    # ------------------------------------------------------------------ #
    # 4. 统计信息区
    # ------------------------------------------------------------------ #
    def _build_summary(self):
        frm = ttk.LabelFrame(self.root, text="统计", padding=8)
        frm.pack(fill="x", padx=8, pady=6)

        self.var_income = tk.StringVar(value="0.00")
        self.var_expense = tk.StringVar(value="0.00")
        self.var_balance = tk.StringVar(value="0.00")

        ttk.Label(frm, text="总收入:").grid(row=0, column=0, sticky="w")
        ttk.Label(frm, textvariable=self.var_income, foreground="green").grid(row=0, column=1, sticky="w", padx=6)
        ttk.Label(frm, text="总支出:").grid(row=0, column=2, sticky="w", padx=(12, 0))
        ttk.Label(frm, textvariable=self.var_expense, foreground="red").grid(row=0, column=3, sticky="w", padx=6)
        ttk.Label(frm, text="结余:").grid(row=0, column=4, sticky="w", padx=(12, 0))
        ttk.Label(frm, textvariable=self.var_balance, font=("Microsoft YaHei", 10, "bold")).grid(row=0, column=5, sticky="w", padx=6)

    # ------------------------------------------------------------------ #
    # 5. 业务逻辑
    # ------------------------------------------------------------------ #
    def submit(self):
        """新增或保存编辑后的记录"""
        # 读取并校验表单
        t_type = self.var_type.get()
        category = self.ent_category.get().strip() or "未分类"
        t_date = self.ent_date.get().strip()
        note = self.ent_note.get().strip()

        try:
            amount = float(self.ent_amount.get())
            if amount <= 0:
                raise ValueError
        except ValueError:
            messagebox.showerror("输入错误", "金额必须为大于 0 的数字")
            return

        if not t_date:
            messagebox.showerror("输入错误", "日期不能为空")
            return

        if self.editing_id is None:
            # 新增：生成新的自增 id
            new_id = (max((r["id"] for r in self.records), default=0)) + 1
            self.records.append({
                "id": new_id, "date": t_date, "type": t_type,
                "category": category, "amount": round(amount, 2), "note": note,
            })
        else:
            # 编辑：更新已有记录
            for r in self.records:
                if r["id"] == self.editing_id:
                    r.update(date=t_date, type=t_type, category=category,
                             amount=round(amount, 2), note=note)
                    break

        self._save()
        self.refresh()
        self.reset_form()

    def start_edit(self):
        """把选中行载入表单，进入编辑模式"""
        sel = self.tree.selection()
        if not sel:
            messagebox.showinfo("提示", "请先在列表中选择一条记录")
            return
        item = self.tree.item(sel[0], "values")
        rec_id = int(item[0])
        rec = next((r for r in self.records if r["id"] == rec_id), None)
        if rec is None:
            return

        self.editing_id = rec_id
        self.var_type.set(rec["type"])
        self.ent_amount.delete(0, tk.END)
        self.ent_amount.insert(0, f"{rec['amount']:.2f}")
        self.ent_category.delete(0, tk.END)
        self.ent_category.insert(0, rec["category"])
        self.ent_date.delete(0, tk.END)
        self.ent_date.insert(0, rec["date"])
        self.ent_note.delete(0, tk.END)
        self.ent_note.insert(0, rec["note"])

        self.btn_submit.config(text="保存", command=self.submit)
        self.ent_amount.focus()

    def delete_selected(self):
        """删除选中的记录"""
        sel = self.tree.selection()
        if not sel:
            messagebox.showinfo("提示", "请先在列表中选择一条记录")
            return
        rec_id = int(self.tree.item(sel[0], "values")[0])
        if not messagebox.askyesno("确认", f"确定删除 id={rec_id} 的这条记录吗？"):
            return
        self.records = [r for r in self.records if r["id"] != rec_id]
        self._save()
        self.refresh()
        self.reset_form()

    def on_select(self, _event):
        """选中列表行时，回填到表单（只读预览，不进入编辑态）"""
        sel = self.tree.selection()
        if not sel or self.editing_id is not None:
            return
        item = self.tree.item(sel[0], "values")
        self.var_type.set(item[2])
        self.ent_amount.delete(0, tk.END)
        self.ent_amount.insert(0, item[4])
        self.ent_category.delete(0, tk.END)
        self.ent_category.insert(0, item[3])
        self.ent_date.delete(0, tk.END)
        self.ent_date.insert(0, item[1])
        self.ent_note.delete(0, tk.END)
        self.ent_note.insert(0, item[5])

    def reset_form(self):
        """清空表单并恢复为新增状态"""
        self.editing_id = None
        self.var_type.set("支出")
        self.ent_amount.delete(0, tk.END)
        self.ent_category.delete(0, tk.END)
        self.ent_date.delete(0, tk.END)
        self.ent_date.insert(0, date.today().isoformat())
        self.ent_note.delete(0, tk.END)
        self.btn_submit.config(text="添加", command=self.submit)

    def refresh(self):
        """刷新列表与统计显示"""
        self.tree.delete(*self.tree.get_children())
        # 按日期升序展示
        for r in sorted(self.records, key=lambda x: x["date"]):
            amount_text = f"{r['amount']:.2f}"
            self.tree.insert("", "end", values=(
                r["id"], r["date"], r["type"], r["category"], amount_text, r["note"]
            ))
        self._update_summary()

    def _update_summary(self):
        income = sum(r["amount"] for r in self.records if r["type"] == "收入")
        expense = sum(r["amount"] for r in self.records if r["type"] == "支出")
        balance = income - expense
        self.var_income.set(f"{income:.2f}")
        self.var_expense.set(f"{expense:.2f}")
        self.var_balance.set(f"{balance:.2f}")

    # ------------------------------------------------------------------ #
    # 6. 持久化
    # ------------------------------------------------------------------ #
    def _load(self):
        if os.path.exists(DATA_FILE):
            try:
                with open(DATA_FILE, "r", encoding="utf-8") as f:
                    self.records = json.load(f)
            except (json.JSONDecodeError, OSError):
                messagebox.showwarning("警告", "账本文件损坏，已忽略旧数据")
                self.records = []
        self.refresh()

    def _save(self):
        with open(DATA_FILE, "w", encoding="utf-8") as f:
            json.dump(self.records, f, ensure_ascii=False, indent=2)

    def export_csv(self):
        """将当前账本导出为 CSV 文件"""
        if not self.records:
            messagebox.showinfo("提示", "暂无数据可导出")
            return
        path = filedialog.asksaveasfilename(
            defaultextension=".csv", filetypes=[("CSV 文件", "*.csv")]
        )
        if not path:
            return
        import csv
        with open(path, "w", encoding="utf-8-sig", newline="") as f:
            writer = csv.writer(f)
            writer.writerow(["id", "日期", "类型", "分类", "金额", "备注"])
            for r in sorted(self.records, key=lambda x: x["date"]):
                writer.writerow([r["id"], r["date"], r["type"],
                                 r["category"], r["amount"], r["note"]])
        messagebox.showinfo("完成", f"已导出到：{path}")


def main():
    root = tk.Tk()
    # 让中文字体显示更舒服
    try:
        root.option_add("*Font", "Microsoft YaHei 10")
    except Exception:
        pass
    Bookkeeper(root)
    root.mainloop()


if __name__ == "__main__":
    main()
