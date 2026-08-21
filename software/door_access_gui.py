"""
门禁系统上位机 - 主程序

基于PyQt5的图形界面，提供实时监控、远程控制、用户管理、
数据统计、系统配置等功能。

主要功能:
- 实时监控(认证事件、日志输出)
- 远程控制(开门、锁定、参数设置)
- 用户管理(增删改查、CSV导入/导出)
- 数据统计(成功率、活跃用户、时间线图表)
- 系统配置(融合参数、配置备份/恢复)

作者: AI Assistant
版本: v2.1
日期: 2025-11-08
"""

import sys
import configparser
import time
from datetime import datetime, timedelta
from PyQt5.QtWidgets import (
    QApplication, QMainWindow, QWidget, QVBoxLayout, QHBoxLayout,
    QLabel, QPushButton, QTextEdit, QTableWidget, QTableWidgetItem,
    QTabWidget, QGroupBox, QLineEdit, QMessageBox, QStatusBar,
    QSpinBox, QDoubleSpinBox, QHeaderView, QComboBox, QDateEdit, QFrame
)
from PyQt5.QtCore import QTimer, Qt, pyqtSignal, QObject, QDate
from PyQt5.QtGui import QFont, QColor
import pyqtgraph as pg
import pandas as pd

from serial_protocol import DoorProtocol, AuthEvent
from database import DoorDatabase


# ==================== 辅助类 ====================

class SignalEmitter(QObject):
    """
    信号发射器（用于跨线程通信）
    
    将来自后台线程的事件通过Qt信号安全地传递到主线程GUI。
    """
    log_signal = pyqtSignal(str)
    auth_signal = pyqtSignal(AuthEvent)
    connected_signal = pyqtSignal()
    disconnected_signal = pyqtSignal()


# ==================== 主界面类 ====================

class DoorAccessGUI(QMainWindow):
    """
    门禁系统主界面
    
    提供完整的门禁系统管理功能，包括：
    - 实时监控标签页：显示认证事件和日志
    - 远程控制标签页：发送控制命令
    - 用户管理标签页：管理用户数据（本地数据库）
    - 数据统计标签页：展示认证统计图表
    - 系统配置标签页：调整融合参数和备份配置
    """
    
    def __init__(self):
        super().__init__()
        
        # 加载配置
        self.config = configparser.ConfigParser()
        self.config.read('config.ini', encoding='utf-8')
        
        # 初始化数据库
        db_file = self.config.get('Database', 'db_file', fallback='door_access.db')
        self.db = DoorDatabase(db_file)
        
        # 初始化通信协议
        host = self.config.get('Network', 'esp32_ip', fallback='192.168.1.100')
        port = self.config.getint('Network', 'port', fallback=8080)
        self.protocol = DoorProtocol(host, port)
        
        self.auto_reconnect = self.config.getboolean('Network', 'auto_reconnect', fallback=True)
        self._manual_disconnect = False
        self._last_reconnect_attempt = 0.0
        
        # 信号发射器
        self.emitter = SignalEmitter()
        self.emitter.log_signal.connect(self.append_log)
        self.emitter.auth_signal.connect(self.on_auth_event)
        self.emitter.connected_signal.connect(self.on_connected)
        self.emitter.disconnected_signal.connect(self.on_disconnected)
        
        # 设置回调
        self.protocol.on_log = self.emitter.log_signal.emit
        self.protocol.on_auth_event = self.emitter.auth_signal.emit
        self.protocol.on_connect = self.emitter.connected_signal.emit
        self.protocol.on_disconnect = self.emitter.disconnected_signal.emit
        
        # 初始化UI
        self.init_ui()
        
        # 定时器
        self.timer = QTimer()
        self.timer.timeout.connect(self.update_status)
        self.timer.start(1000)  # 每秒更新一次
    
    # ==================== UI初始化 ====================
    
    def init_ui(self):
        """初始化界面（主窗口、标签页、状态栏）"""
        self.setWindowTitle("智能门禁管理系统")
        self.setGeometry(50, 50, 1600, 1000)
        self.setMinimumSize(1400, 900)
        
        # 主窗口
        central_widget = QWidget()
        self.setCentralWidget(central_widget)
        layout = QVBoxLayout(central_widget)
        
        # 顶部连接区域
        conn_group = self.create_connection_group()
        layout.addWidget(conn_group)
        
        # 标签页
        tabs = QTabWidget()
        tabs.addTab(self.create_monitor_tab(), "👁 实时监控")
        tabs.addTab(self.create_control_tab(), "🎮 远程控制")
        tabs.addTab(self.create_user_tab(), "👤 用户管理")
        tabs.addTab(self.create_stats_tab(), "📈 数据统计")
        tabs.addTab(self.create_config_tab(), "⚙️ 系统配置")
        layout.addWidget(tabs)
        
        # 状态栏
        self.statusBar = QStatusBar()
        self.setStatusBar(self.statusBar)
        self.statusBar.showMessage("未连接")
        
        # 应用样式
        self.apply_style()
    
    # ==================== UI组件创建 ====================
    
    def create_connection_group(self) -> QGroupBox:
        """创建连接控制区域"""
        group = QGroupBox("网络连接")
        layout = QHBoxLayout()
        
        # IP地址（加大）
        layout.addWidget(QLabel("ESP32地址:"))
        self.ip_edit = QLineEdit(self.config.get('Network', 'esp32_ip'))
        self.ip_edit.setMinimumWidth(250)
        self.ip_edit.setMaximumWidth(300)
        layout.addWidget(self.ip_edit)
        
        # 端口（加大）
        layout.addWidget(QLabel("端口:"))
        self.port_spin = QSpinBox()
        self.port_spin.setRange(1, 65535)
        self.port_spin.setValue(self.config.getint('Network', 'port'))
        self.port_spin.setMinimumWidth(120)
        self.port_spin.setMaximumWidth(150)
        layout.addWidget(self.port_spin)
        
        # 连接按钮（加大）
        self.connect_btn = QPushButton("连接")
        self.connect_btn.clicked.connect(self.toggle_connection)
        self.connect_btn.setMinimumWidth(140)
        self.connect_btn.setMaximumWidth(180)
        layout.addWidget(self.connect_btn)
        
        # 状态指示
        self.conn_status_label = QLabel("● 未连接")
        self.conn_status_label.setStyleSheet("color: red; font-weight: bold;")
        layout.addWidget(self.conn_status_label)
        
        layout.addStretch()
        group.setLayout(layout)
        return group
    
    def create_monitor_tab(self) -> QWidget:
        """创建监控标签页"""
        from PyQt5.QtWidgets import QScrollArea
        
        # 创建滚动区域
        scroll = QScrollArea()
        scroll.setWidgetResizable(True)
        scroll.setFrameShape(QScrollArea.NoFrame)
        
        # 内容容器
        content_widget = QWidget()
        layout = QVBoxLayout()
        layout.setSpacing(20)
        layout.setContentsMargins(20, 20, 20, 20)
        
        # 融合得分显示
        score_group = QGroupBox("当前融合状态")
        score_layout = QHBoxLayout()
        
        self.score_label = QLabel("融合得分: --")
        self.score_label.setFont(QFont("Arial", 24, QFont.Bold))
        score_layout.addWidget(self.score_label)
        
        self.decision_label = QLabel("决策: --")
        self.decision_label.setFont(QFont("Arial", 20))
        score_layout.addWidget(self.decision_label)
        
        score_layout.addStretch()
        score_group.setLayout(score_layout)
        layout.addWidget(score_group)
        
        # 实时日志
        log_group = QGroupBox("实时日志")
        log_layout = QVBoxLayout()
        
        self.log_text = QTextEdit()
        self.log_text.setReadOnly(True)
        self.log_text.setMaximumHeight(200)
        log_layout.addWidget(self.log_text)
        
        # 日志操作按钮
        log_btn_layout = QHBoxLayout()
        
        clear_log_btn = QPushButton("🗑 清空日志")
        clear_log_btn.clicked.connect(self.clear_log)
        clear_log_btn.setMaximumWidth(120)
        log_btn_layout.addWidget(clear_log_btn)
        
        export_log_btn = QPushButton("💾 导出日志")
        export_log_btn.clicked.connect(self.export_log)
        export_log_btn.setMaximumWidth(120)
        log_btn_layout.addWidget(export_log_btn)
        
        log_btn_layout.addStretch()
        log_layout.addLayout(log_btn_layout)
        
        log_group.setLayout(log_layout)
        layout.addWidget(log_group)
        
        # 认证记录表格
        table_group = QGroupBox("最近认证记录")
        table_layout = QVBoxLayout()
        
        self.auth_table = QTableWidget()
        self.auth_table.setColumnCount(7)
        self.auth_table.setHorizontalHeaderLabels([
            "时间", "用户ID", "认证方式", "结果", "置信度", "融合得分", "决策"
        ])
        
        # 设置表格高度（防止遮挡按钮）
        self.auth_table.setMinimumHeight(300)
        self.auth_table.setMaximumHeight(400)
        
        # 设置列宽 - 按内容调整
        header = self.auth_table.horizontalHeader()
        header.setSectionResizeMode(0, QHeaderView.ResizeToContents)  # 时间
        header.setSectionResizeMode(1, QHeaderView.ResizeToContents)  # 用户ID
        header.setSectionResizeMode(2, QHeaderView.ResizeToContents)  # 认证方式
        header.setSectionResizeMode(3, QHeaderView.ResizeToContents)  # 结果
        header.setSectionResizeMode(4, QHeaderView.ResizeToContents)  # 置信度
        header.setSectionResizeMode(5, QHeaderView.ResizeToContents)  # 融合得分
        header.setSectionResizeMode(6, QHeaderView.Stretch)  # 决策（自动填充剩余空间）
        
        table_layout.addWidget(self.auth_table)
        
        # 表格操作按钮
        table_btn_layout = QHBoxLayout()
        
        refresh_btn = QPushButton("🔄 刷新")
        refresh_btn.clicked.connect(self.refresh_auth_table)
        refresh_btn.setMaximumWidth(200)
        table_btn_layout.addWidget(refresh_btn)
        
        clear_data_btn = QPushButton("🗑 清除所有记录")
        clear_data_btn.clicked.connect(self.clear_all_data)
        clear_data_btn.setMaximumWidth(270)
        clear_data_btn.setStyleSheet("QPushButton { background-color: #8B0000; }")
        table_btn_layout.addWidget(clear_data_btn)
        
        table_btn_layout.addStretch()
        table_layout.addLayout(table_btn_layout)
        
        table_group.setLayout(table_layout)
        layout.addWidget(table_group)
        
        # 设置内容到容器
        content_widget.setLayout(layout)
        
        # 把内容放到滚动区域
        scroll.setWidget(content_widget)
        
        return scroll
    
    def create_control_tab(self) -> QWidget:
        """创建控制标签页"""
        from PyQt5.QtWidgets import QScrollArea
        
        scroll = QScrollArea()
        scroll.setWidgetResizable(True)
        scroll.setFrameShape(QScrollArea.NoFrame)
        
        content_widget = QWidget()
        layout = QVBoxLayout()
        layout.setSpacing(20)
        layout.setContentsMargins(20, 20, 20, 20)
        
        # 远程控制
        control_group = QGroupBox("远程控制")
        control_layout = QVBoxLayout()
        
        # 开门按钮
        unlock_btn = QPushButton("🔓 远程开门")
        unlock_btn.setMinimumHeight(60)
        unlock_btn.setFont(QFont("Arial", 16))
        unlock_btn.clicked.connect(self.remote_unlock)
        control_layout.addWidget(unlock_btn)
        
        # 锁定按钮
        lock_btn = QPushButton("🔒 紧急锁定")
        lock_btn.setMinimumHeight(60)
        lock_btn.setFont(QFont("Arial", 16))
        lock_btn.clicked.connect(self.emergency_lock)
        control_layout.addWidget(lock_btn)
        
        # 重置融合
        reset_btn = QPushButton("🔄 重置融合引擎")
        reset_btn.setMinimumHeight(50)
        reset_btn.clicked.connect(self.reset_fusion)
        control_layout.addWidget(reset_btn)
        
        # 同步时间
        sync_time_btn = QPushButton("🕐 同步RTC时间")
        sync_time_btn.setMinimumHeight(50)
        sync_time_btn.clicked.connect(self.sync_time)
        control_layout.addWidget(sync_time_btn)
        
        control_layout.addStretch()
        control_group.setLayout(control_layout)
        layout.addWidget(control_group)
        
        content_widget.setLayout(layout)
        scroll.setWidget(content_widget)
        return scroll
    
    def create_user_tab(self) -> QWidget:
        """创建用户管理标签页"""
        from PyQt5.QtWidgets import QScrollArea
        
        scroll = QScrollArea()
        scroll.setWidgetResizable(True)
        scroll.setFrameShape(QScrollArea.NoFrame)
        
        content_widget = QWidget()
        layout = QVBoxLayout()
        layout.setSpacing(20)
        layout.setContentsMargins(20, 20, 20, 20)
        
        # ========== 用户列表 ==========
        user_list_group = QGroupBox("👥 用户列表")
        user_list_layout = QVBoxLayout()
        
        # 用户表格
        self.user_table = QTableWidget()
        self.user_table.setColumnCount(7)
        self.user_table.setHorizontalHeaderLabels([
            "用户ID", "姓名", "指纹数", "NFC数", "PIN", "创建时间", "最后访问"
        ])
        self.user_table.setFixedHeight(300)
        
        # 设置列宽
        header = self.user_table.horizontalHeader()
        header.setSectionResizeMode(0, QHeaderView.ResizeToContents)
        header.setSectionResizeMode(1, QHeaderView.Stretch)
        header.setSectionResizeMode(2, QHeaderView.ResizeToContents)
        header.setSectionResizeMode(3, QHeaderView.ResizeToContents)
        header.setSectionResizeMode(4, QHeaderView.ResizeToContents)
        header.setSectionResizeMode(5, QHeaderView.ResizeToContents)
        header.setSectionResizeMode(6, QHeaderView.ResizeToContents)
        
        user_list_layout.addWidget(self.user_table)
        
        # 按钮区域
        user_btn_layout = QHBoxLayout()
        
        refresh_user_btn = QPushButton("🔄 刷新")
        refresh_user_btn.clicked.connect(self.refresh_user_table)
        refresh_user_btn.setMaximumWidth(100)
        user_btn_layout.addWidget(refresh_user_btn)
        
        add_user_btn = QPushButton("➕ 添加用户")
        add_user_btn.clicked.connect(self.add_user_dialog)
        add_user_btn.setMaximumWidth(120)
        user_btn_layout.addWidget(add_user_btn)
        
        edit_user_btn = QPushButton("✏️ 编辑")
        edit_user_btn.clicked.connect(self.edit_user_dialog)
        edit_user_btn.setMaximumWidth(100)
        user_btn_layout.addWidget(edit_user_btn)
        
        delete_user_btn = QPushButton("🗑 删除")
        delete_user_btn.clicked.connect(self.delete_user_dialog)
        delete_user_btn.setMaximumWidth(100)
        delete_user_btn.setStyleSheet("QPushButton { background-color: #8B0000; }")
        user_btn_layout.addWidget(delete_user_btn)
        
        view_history_btn = QPushButton("📜 查看记录")
        view_history_btn.clicked.connect(self.view_user_history)
        view_history_btn.setMaximumWidth(120)
        user_btn_layout.addWidget(view_history_btn)
        
        user_btn_layout.addStretch()
        user_list_layout.addLayout(user_btn_layout)
        
        user_list_group.setLayout(user_list_layout)
        layout.addWidget(user_list_group)
        
        # ========== 批量操作 ==========
        batch_group = QGroupBox("📦 批量操作")
        batch_layout = QHBoxLayout()
        
        import_csv_btn = QPushButton("📥 从CSV导入")
        import_csv_btn.clicked.connect(self.import_users_from_csv)
        import_csv_btn.setMinimumHeight(40)
        batch_layout.addWidget(import_csv_btn)
        
        export_csv_btn = QPushButton("📤 导出到CSV")
        export_csv_btn.clicked.connect(self.export_users_to_csv)
        export_csv_btn.setMinimumHeight(40)
        batch_layout.addWidget(export_csv_btn)
        
        batch_group.setLayout(batch_layout)
        layout.addWidget(batch_group)
        
        layout.addStretch()
        content_widget.setLayout(layout)
        scroll.setWidget(content_widget)
        
        # 初始加载用户列表
        self.refresh_user_table()
        
        return scroll
    
    def create_stats_tab(self) -> QWidget:
        """创建统计标签页（增强版）"""
        from PyQt5.QtWidgets import QScrollArea
        
        # 创建滚动区域
        scroll = QScrollArea()
        scroll.setWidgetResizable(True)
        scroll.setFrameShape(QScrollArea.NoFrame)
        
        # 内容容器
        content_widget = QWidget()
        layout = QVBoxLayout()
        layout.setSpacing(24)
        layout.setContentsMargins(24, 24, 24, 24)
        
        # 时间范围选择
        range_group = QGroupBox("时间范围")
        range_layout = QHBoxLayout()
        
        range_layout.addWidget(QLabel("统计范围:"))
        self.stats_range_combo = QComboBox()
        self.stats_range_combo.addItems(["今日", "近7天", "近30天", "本月", "全部", "自定义"])
        self.stats_range_combo.currentIndexChanged.connect(self.on_stats_range_changed)
        range_layout.addWidget(self.stats_range_combo)
        
        range_layout.addWidget(QLabel("  起始日期:"))
        self.stats_start_date = QDateEdit()
        self.stats_start_date.setDate(QDate.currentDate().addDays(-7))
        self.stats_start_date.setCalendarPopup(True)
        self.stats_start_date.setEnabled(False)
        range_layout.addWidget(self.stats_start_date)
        
        range_layout.addWidget(QLabel("  结束日期:"))
        self.stats_end_date = QDateEdit()
        self.stats_end_date.setDate(QDate.currentDate())
        self.stats_end_date.setCalendarPopup(True)
        self.stats_end_date.setEnabled(False)
        range_layout.addWidget(self.stats_end_date)
        
        refresh_stats_btn = QPushButton("刷新统计")
        refresh_stats_btn.clicked.connect(self.refresh_stats)
        refresh_stats_btn.setMaximumWidth(100)
        range_layout.addWidget(refresh_stats_btn)
        
        export_excel_btn = QPushButton("导出Excel")
        export_excel_btn.clicked.connect(self.export_to_excel)
        export_excel_btn.setMaximumWidth(100)
        range_layout.addWidget(export_excel_btn)
        
        range_layout.addStretch()
        range_group.setLayout(range_layout)
        layout.addWidget(range_group)
        
        # 统计摘要（使用卡片式布局）
        summary_group = QGroupBox("统计概览")
        summary_layout = QHBoxLayout()
        summary_layout.setSpacing(20)
        
        # 总认证次数（蓝色）
        self.total_card = self.create_stat_card("总认证", "0", "#0A84FF")
        summary_layout.addWidget(self.total_card)
        
        # 成功次数（绿色）
        self.success_card = self.create_stat_card("成功", "0", "#30D158")
        summary_layout.addWidget(self.success_card)
        
        # 失败次数（红色）
        self.failed_card = self.create_stat_card("失败", "0", "#FF453A")
        summary_layout.addWidget(self.failed_card)
        
        # 成功率（紫色）
        self.success_rate_card = self.create_stat_card("成功率", "0%", "#BF5AF2")
        summary_layout.addWidget(self.success_rate_card)
        
        summary_group.setLayout(summary_layout)
        layout.addWidget(summary_group)
        
        # 详细统计（左右分栏）
        detail_layout = QHBoxLayout()
        
        # 左侧：认证方式统计
        type_group = QGroupBox("各认证方式统计")
        type_layout = QVBoxLayout()
        self.type_stats_label = QLabel("暂无数据")
        self.type_stats_label.setFont(QFont("Consolas", 10))
        type_layout.addWidget(self.type_stats_label)
        type_group.setLayout(type_layout)
        detail_layout.addWidget(type_group)
        
        # 右侧：用户活跃度TOP5
        user_group = QGroupBox("用户活跃度 TOP5")
        user_layout = QVBoxLayout()
        self.user_stats_label = QLabel("暂无数据")
        self.user_stats_label.setFont(QFont("Consolas", 10))
        user_layout.addWidget(self.user_stats_label)
        user_group.setLayout(user_layout)
        detail_layout.addWidget(user_group)
        
        layout.addLayout(detail_layout)
        
        # 图表展示
        chart_group = QGroupBox("认证趋势图（按时间）")
        chart_layout = QVBoxLayout()
        
        # 使用pyqtgraph绘制图表（深色主题）
        self.stats_chart = pg.PlotWidget()
        self.stats_chart.setBackground('#1C1C2E')  # 深蓝背景
        self.stats_chart.showGrid(x=True, y=True, alpha=0.2)
        self.stats_chart.setLabel('left', '认证次数', color='#FFFFFF', size='16px')
        self.stats_chart.setLabel('bottom', '时间', color='#FFFFFF', size='16px')
        
        # 设置坐标轴颜色为白色
        self.stats_chart.getAxis('left').setPen('#8E8E93')
        self.stats_chart.getAxis('left').setTextPen('#FFFFFF')
        self.stats_chart.getAxis('bottom').setPen('#8E8E93')
        self.stats_chart.getAxis('bottom').setTextPen('#FFFFFF')
        
        chart_layout.addWidget(self.stats_chart)
        
        chart_group.setLayout(chart_layout)
        layout.addWidget(chart_group)
        
        # 设置内容到容器
        content_widget.setLayout(layout)
        
        # 把内容放到滚动区域
        scroll.setWidget(content_widget)
        
        return scroll
    
    def create_stat_card(self, title: str, value: str, color: str = "#0A84FF") -> QGroupBox:
        """创建统计卡片（深色主题，超大字体）"""
        card = QGroupBox()
        card.setStyleSheet(f"""
            QGroupBox {{
                border: 2px solid {color};
                border-radius: 16px;
                margin-top: 12px;
                padding: 32px 24px;
                background-color: #2C2C3E;
                min-width: 200px;
            }}
        """)
        
        layout = QVBoxLayout()
        layout.setSpacing(16)
        
        title_label = QLabel(title)
        title_label.setFont(QFont("Microsoft YaHei", 18))
        title_label.setAlignment(Qt.AlignCenter)
        title_label.setStyleSheet("color: #8E8E93;")
        layout.addWidget(title_label)
        
        value_label = QLabel(value)
        value_label.setFont(QFont("Microsoft YaHei", 36, QFont.Bold))
        value_label.setAlignment(Qt.AlignCenter)
        value_label.setStyleSheet(f"color: {color};")
        layout.addWidget(value_label)
        
        card.setLayout(layout)
        
        # 保存value_label引用以便更新
        card.value_label = value_label
        
        return card
    
    def on_stats_range_changed(self, index):
        """统计范围改变时的处理"""
        is_custom = (index == 5)  # "自定义"选项
        self.stats_start_date.setEnabled(is_custom)
        self.stats_end_date.setEnabled(is_custom)
        
        if not is_custom:
            # 自动刷新统计
            self.refresh_stats()
    
    def create_config_tab(self) -> QWidget:
        """创建配置标签页"""
        from PyQt5.QtWidgets import QScrollArea
        
        scroll = QScrollArea()
        scroll.setWidgetResizable(True)
        scroll.setFrameShape(QScrollArea.NoFrame)
        
        content_widget = QWidget()
        layout = QVBoxLayout()
        layout.setSpacing(20)
        layout.setContentsMargins(20, 20, 20, 20)
        
        # 融合参数配置
        fusion_group = QGroupBox("融合引擎参数")
        fusion_layout = QVBoxLayout()
        
        # 授权阈值
        grant_layout = QHBoxLayout()
        grant_layout.addWidget(QLabel("授权阈值:"))
        self.grant_spin = QDoubleSpinBox()
        self.grant_spin.setRange(0.0, 1.0)
        self.grant_spin.setSingleStep(0.05)
        self.grant_spin.setValue(self.config.getfloat('Fusion', 'threshold_grant', fallback=0.45))
        grant_layout.addWidget(self.grant_spin)
        grant_layout.addStretch()
        fusion_layout.addLayout(grant_layout)
        
        # 拒绝阈值
        deny_layout = QHBoxLayout()
        deny_layout.addWidget(QLabel("拒绝阈值:"))
        self.deny_spin = QDoubleSpinBox()
        self.deny_spin.setRange(0.0, 1.0)
        self.deny_spin.setSingleStep(0.05)
        self.deny_spin.setValue(self.config.getfloat('Fusion', 'threshold_deny', fallback=0.20))
        deny_layout.addWidget(self.deny_spin)
        deny_layout.addStretch()
        fusion_layout.addLayout(deny_layout)
        
        # 权重配置
        fusion_layout.addWidget(QLabel("\n模态权重:"))
        
        fp_layout = QHBoxLayout()
        fp_layout.addWidget(QLabel("指纹权重:"))
        self.fp_weight_spin = QDoubleSpinBox()
        self.fp_weight_spin.setRange(0.0, 1.0)
        self.fp_weight_spin.setSingleStep(0.05)
        self.fp_weight_spin.setValue(self.config.getfloat('Fusion', 'weight_fingerprint', fallback=0.50))
        fp_layout.addWidget(self.fp_weight_spin)
        fp_layout.addStretch()
        fusion_layout.addLayout(fp_layout)
        
        nfc_layout = QHBoxLayout()
        nfc_layout.addWidget(QLabel("NFC权重:"))
        self.nfc_weight_spin = QDoubleSpinBox()
        self.nfc_weight_spin.setRange(0.0, 1.0)
        self.nfc_weight_spin.setSingleStep(0.05)
        self.nfc_weight_spin.setValue(self.config.getfloat('Fusion', 'weight_nfc', fallback=0.35))
        nfc_layout.addWidget(self.nfc_weight_spin)
        nfc_layout.addStretch()
        fusion_layout.addLayout(nfc_layout)
        
        pin_layout = QHBoxLayout()
        pin_layout.addWidget(QLabel("PIN权重:"))
        self.pin_weight_spin = QDoubleSpinBox()
        self.pin_weight_spin.setRange(0.0, 1.0)
        self.pin_weight_spin.setSingleStep(0.05)
        self.pin_weight_spin.setValue(self.config.getfloat('Fusion', 'weight_pin', fallback=0.15))
        pin_layout.addWidget(self.pin_weight_spin)
        pin_layout.addStretch()
        fusion_layout.addLayout(pin_layout)
        
        # 按钮区域
        btn_layout = QHBoxLayout()
        
        apply_btn = QPushButton("📤 应用参数到设备")
        apply_btn.clicked.connect(self.apply_fusion_params)
        apply_btn.setMinimumHeight(45)
        btn_layout.addWidget(apply_btn)
        
        query_btn = QPushButton("🔍 查询当前配置")
        query_btn.clicked.connect(self.query_device_config)
        query_btn.setMinimumHeight(45)
        btn_layout.addWidget(query_btn)
        
        fusion_layout.addLayout(btn_layout)
        
        fusion_group.setLayout(fusion_layout)
        layout.addWidget(fusion_group)
        
        # ========== 系统配置 ==========
        system_group = QGroupBox("⚙️ 系统配置")
        system_layout = QVBoxLayout()
        
        # WiFi配置
        wifi_layout = QVBoxLayout()
        wifi_label = QLabel("📡 WiFi配置(ESP32)")
        wifi_label.setStyleSheet("font-weight: bold; font-size: 13px;")
        wifi_layout.addWidget(wifi_label)
        
        wifi_form = QHBoxLayout()
        wifi_form.addWidget(QLabel("SSID:"))
        self.wifi_ssid_input = QLineEdit()
        self.wifi_ssid_input.setPlaceholderText("输入WiFi名称")
        self.wifi_ssid_input.setMaxLength(32)
        wifi_form.addWidget(self.wifi_ssid_input)
        
        wifi_form.addWidget(QLabel("密码:"))
        self.wifi_password_input = QLineEdit()
        self.wifi_password_input.setPlaceholderText("输入WiFi密码(8-63字符)")
        self.wifi_password_input.setEchoMode(QLineEdit.Password)
        self.wifi_password_input.setMaxLength(63)
        wifi_form.addWidget(self.wifi_password_input)
        
        wifi_layout.addLayout(wifi_form)
        
        wifi_btn_layout = QHBoxLayout()
        set_wifi_btn = QPushButton("💾 保存WiFi配置")
        set_wifi_btn.clicked.connect(self.set_wifi_config)
        set_wifi_btn.setMinimumHeight(35)
        wifi_btn_layout.addWidget(set_wifi_btn)
        
        get_wifi_btn = QPushButton("🔍 查询WiFi配置")
        get_wifi_btn.clicked.connect(self.get_wifi_config)
        get_wifi_btn.setMinimumHeight(35)
        wifi_btn_layout.addWidget(get_wifi_btn)
        
        wifi_layout.addLayout(wifi_btn_layout)
        system_layout.addLayout(wifi_layout)
        
        # 分隔线
        line = QFrame()
        line.setFrameShape(QFrame.HLine)
        line.setFrameShadow(QFrame.Sunken)
        system_layout.addWidget(line)
        
        # 系统控制
        control_label = QLabel("🎛️ 系统控制")
        control_label.setStyleSheet("font-weight: bold; font-size: 13px;")
        system_layout.addWidget(control_label)
        
        control_btn_layout = QHBoxLayout()
        
        esp_status_btn = QPushButton("📊 ESP32状态")
        esp_status_btn.clicked.connect(self.get_esp_status)
        esp_status_btn.setMinimumHeight(35)
        control_btn_layout.addWidget(esp_status_btn)
        
        esp_reboot_btn = QPushButton("🔄 重启ESP32")
        esp_reboot_btn.clicked.connect(self.reboot_esp32)
        esp_reboot_btn.setMinimumHeight(35)
        control_btn_layout.addWidget(esp_reboot_btn)
        
        esp_factory_btn = QPushButton("⚠️ ESP32恢复出厂")
        esp_factory_btn.clicked.connect(self.esp_factory_reset)
        esp_factory_btn.setMinimumHeight(35)
        esp_factory_btn.setStyleSheet("background-color: #8B0000;")
        control_btn_layout.addWidget(esp_factory_btn)
        
        system_layout.addLayout(control_btn_layout)
        
        system_group.setLayout(system_layout)
        layout.addWidget(system_group)
        
        # ========== 配置备份/恢复 ==========
        backup_group = QGroupBox("💾 配置备份/恢复")
        backup_layout = QVBoxLayout()
        
        # 配置备份按钮行
        config_backup_layout = QHBoxLayout()
        
        backup_config_btn = QPushButton("💾 备份配置到文件")
        backup_config_btn.clicked.connect(self.backup_config_to_file)
        backup_config_btn.setMinimumHeight(40)
        config_backup_layout.addWidget(backup_config_btn)
        
        restore_config_btn = QPushButton("📥 从文件恢复配置")
        restore_config_btn.clicked.connect(self.restore_config_from_file)
        restore_config_btn.setMinimumHeight(40)
        config_backup_layout.addWidget(restore_config_btn)
        
        backup_layout.addLayout(config_backup_layout)
        
        # 数据库备份按钮行
        db_backup_layout = QHBoxLayout()
        
        backup_db_btn = QPushButton("💾 备份整个数据库")
        backup_db_btn.clicked.connect(self.backup_database)
        backup_db_btn.setMinimumHeight(40)
        db_backup_layout.addWidget(backup_db_btn)
        
        backup_layout.addLayout(db_backup_layout)
        
        # 说明文本
        info_label = QLabel(
            "• 配置备份: 仅备份融合参数等配置信息\n"
            "• 数据库备份: 备份用户、日志等所有数据"
        )
        info_label.setStyleSheet("color: #888; font-size: 11px;")
        backup_layout.addWidget(info_label)
        
        backup_group.setLayout(backup_layout)
        layout.addWidget(backup_group)
        
        layout.addStretch()
        content_widget.setLayout(layout)
        
        # 把内容放到滚动区域
        scroll.setWidget(content_widget)
        
        return scroll
    
    def apply_style(self):
        """应用深色主题 - 蓝底白字，清晰大气"""
        self.setStyleSheet("""
            /* ============ Dark Theme - 深色主题 ============ */
            
            /* 主窗口 - 深蓝背景 */
            QMainWindow {
                background-color: #1C1C2E;
            }
            
            /* 分组框 - 深色卡片 + 白字（超大字体） */
            QGroupBox {
                font-weight: 600;
                font-size: 20px;
                font-family: -apple-system, "SF Pro Display", "PingFang SC", "Microsoft YaHei";
                border: 1px solid #3A3A4C;
                border-radius: 16px;
                margin-top: 20px;
                padding: 36px;
                background-color: #2C2C3E;
                color: #FFFFFF;
            }
            QGroupBox::title {
                subcontrol-origin: margin;
                left: 20px;
                padding: 0 12px;
                color: #FFFFFF;
                font-size: 26px;
                font-weight: 700;
                letter-spacing: 0.5px;
            }
            
            /* 标签页 - Apple精致风格 */
            QTabWidget::pane {
                border: none;
                background-color: transparent;
                border-radius: 0;
                padding: 8px 0 0 0;
            }
            QTabBar::tab {
                background: transparent;
                border: none;
                border-bottom: 3px solid transparent;
                padding: 20px 40px;
                margin-right: 8px;
                font-size: 21px;
                font-family: -apple-system, "SF Pro Display", "PingFang SC", "Microsoft YaHei";
                color: #8E8E93;
                font-weight: 500;
                letter-spacing: 0.4px;
            }
            QTabBar::tab:selected {
                background: transparent;
                border-bottom: 3px solid #0A84FF;
                color: #FFFFFF;
                font-weight: 700;
            }
            QTabBar::tab:hover:!selected {
                color: #FFFFFF;
                background: rgba(255, 255, 255, 0.05);
            }
            
            /* 按钮 - 亮蓝色（超大超清晰） */
            QPushButton {
                background-color: #0A84FF;
                color: #FFFFFF;
                border: none;
                padding: 18px 48px;
                border-radius: 14px;
                font-size: 22px;
                font-family: -apple-system, "SF Pro Display", "PingFang SC", "Microsoft YaHei";
                font-weight: 700;
                letter-spacing: 0.5px;
                min-height: 32px;
            }
            QPushButton:hover {
                background-color: #409CFF;
            }
            QPushButton:pressed {
                background-color: #0070E0;
            }
            QPushButton:disabled {
                background-color: #3A3A4C;
                color: #636366;
            }
            
            /* 输入框 - 深色主题（白字大号） */
            QLineEdit, QSpinBox, QDoubleSpinBox, QDateEdit {
                padding: 14px 20px;
                border: 1px solid #3A3A4C;
                border-radius: 12px;
                background-color: #1C1C2E;
                font-size: 20px;
                font-family: -apple-system, "SF Pro Text", "PingFang SC", "Microsoft YaHei";
                color: #FFFFFF;
            }
            QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QDateEdit:focus {
                border: 2px solid #0A84FF;
                background-color: #2C2C3E;
                padding: 13px 19px;
            }
            QLineEdit:hover, QSpinBox:hover, QDoubleSpinBox:hover, QDateEdit:hover {
                border: 1px solid #48484A;
            }
            
            /* 下拉框 - 深色主题 */
            QComboBox {
                padding: 14px 20px;
                border: 1px solid #3A3A4C;
                border-radius: 12px;
                background-color: #1C1C2E;
                font-size: 20px;
                font-family: -apple-system, "SF Pro Text", "PingFang SC", "Microsoft YaHei";
                color: #FFFFFF;
            }
            QComboBox:focus {
                border: 2px solid #0A84FF;
                padding: 13px 19px;
            }
            QComboBox:hover {
                border: 1px solid #48484A;
            }
            QComboBox::drop-down {
                border: none;
                width: 40px;
            }
            QComboBox::down-arrow {
                image: none;
                border-left: 6px solid transparent;
                border-right: 6px solid transparent;
                border-top: 6px solid #8E8E93;
                width: 0;
                height: 0;
            }
            
            /* 文本框 - 深色主题大字 */
            QTextEdit {
                border: 1px solid #3A3A4C;
                border-radius: 12px;
                background-color: #1C1C2E;
                padding: 20px;
                font-family: "SF Mono", Consolas, "Courier New", monospace;
                font-size: 16px;
                color: #FFFFFF;
                line-height: 1.6;
            }
            QTextEdit:focus {
                border: 2px solid #0A84FF;
                padding: 19px;
            }
            
            /* 表格 - 深色主题大字体 */
            QTableWidget {
                border: 1px solid #3A3A4C;
                border-radius: 12px;
                background-color: #1C1C2E;
                gridline-color: #2C2C3E;
                selection-background-color: #0A84FF;
            }
            QTableWidget::item {
                padding: 16px 24px;
                border: none;
                color: #FFFFFF;
                font-size: 18px;
                font-family: -apple-system, "SF Pro Text", "PingFang SC", "Microsoft YaHei";
            }
            QTableWidget::item:selected {
                background-color: #0A84FF;
                color: #FFFFFF;
            }
            QTableWidget::item:hover {
                background-color: #2C2C3E;
            }
            QHeaderView::section {
                background-color: #2C2C3E;
                padding: 16px 24px;
                border: none;
                border-bottom: 2px solid #3A3A4C;
                font-weight: 700;
                font-size: 18px;
                font-family: -apple-system, "SF Pro Text", "PingFang SC", "Microsoft YaHei";
                color: #FFFFFF;
                letter-spacing: 0.4px;
            }
            QHeaderView::section:hover {
                background-color: #3A3A4C;
            }
            
            /* 状态栏 - 深色主题 */
            QStatusBar {
                background-color: #2C2C3E;
                border-top: 1px solid #3A3A4C;
                font-size: 17px;
                font-family: -apple-system, "SF Pro Text", "PingFang SC", "Microsoft YaHei";
                color: #8E8E93;
                padding: 10px 20px;
            }
            
            /* 滚动条 - 深色主题 */
            QScrollBar:vertical {
                background: #2C2C3E;
                width: 12px;
                margin: 0;
                border-radius: 6px;
            }
            QScrollBar::handle:vertical {
                background: #48484A;
                border-radius: 6px;
                min-height: 50px;
            }
            QScrollBar::handle:vertical:hover {
                background: #636366;
            }
            QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
                height: 0px;
            }
            QScrollBar:horizontal {
                background: #2C2C3E;
                height: 12px;
                margin: 0;
                border-radius: 6px;
            }
            QScrollBar::handle:horizontal {
                background: #48484A;
                border-radius: 6px;
                min-width: 50px;
            }
            QScrollBar::handle:horizontal:hover {
                background: #636366;
            }
            QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal {
                width: 0px;
            }
            
            /* Label - 白色大字 */
            QLabel {
                color: #FFFFFF;
                font-size: 18px;
                font-family: -apple-system, "SF Pro Text", "PingFang SC", "Microsoft YaHei";
            }
            
            /* 主容器 - 深蓝背景 */
            QWidget {
                background-color: #1C1C2E;
                font-family: -apple-system, "SF Pro Text", "PingFang SC", "Microsoft YaHei";
            }
        """)
    
    # ========== 连接控制 ==========
    
    def toggle_connection(self):
        """切换连接状态"""
        host = self.ip_edit.text().strip()
        port = self.port_spin.value()
        self.protocol.host = host
        self.protocol.port = port

        if self.protocol.connected:
            self._manual_disconnect = True
            self._last_reconnect_attempt = time.time()
            self.protocol.disconnect()
        else:
            self._manual_disconnect = False
            self._last_reconnect_attempt = time.time()
            if not self.protocol.connect():
                self.statusBar.showMessage("连接失败，请检查网络设置")

    def on_connected(self):
        """连接成功回调"""
        self._manual_disconnect = False
        self.connect_btn.setText("断开")
        self.conn_status_label.setText("● 已连接")
        self.conn_status_label.setStyleSheet("color: green; font-weight: bold;")
        self.statusBar.showMessage(f"已连接到 {self.protocol.host}:{self.protocol.port}")

    def on_disconnected(self):
        """断开连接回调"""
        self.connect_btn.setText("连接")
        self.conn_status_label.setText("● 未连接")
        self.conn_status_label.setStyleSheet("color: red; font-weight: bold;")
        if self._manual_disconnect:
            self.statusBar.showMessage("连接已断开")
        else:
            self.statusBar.showMessage("连接丢失，等待自动重连...")
    
    # ========== 日志处理 ==========
    
    def append_log(self, msg: str):
        """追加日志"""
        self.log_text.append(msg)
        # 限制最大行数
        max_lines = self.config.getint('UI', 'max_log_lines', fallback=1000)
        if self.log_text.document().lineCount() > max_lines:
            cursor = self.log_text.textCursor()
            cursor.movePosition(cursor.Start)
            cursor.select(cursor.LineUnderCursor)
            cursor.removeSelectedText()
            cursor.deleteChar()
    
    def clear_log(self):
        """清空日志"""
        reply = QMessageBox.question(
            self, "确认", "确定要清空实时日志吗？",
            QMessageBox.Yes | QMessageBox.No
        )
        if reply == QMessageBox.Yes:
            self.log_text.clear()
            self.append_log("[系统] 日志已清空")
    
    def export_log(self):
        """导出日志到文件"""
        from PyQt5.QtWidgets import QFileDialog
        filename, _ = QFileDialog.getSaveFileName(
            self, "导出日志", f"log_{datetime.now().strftime('%Y%m%d_%H%M%S')}.txt",
            "文本文件 (*.txt)"
        )
        if filename:
            try:
                with open(filename, 'w', encoding='utf-8') as f:
                    f.write(self.log_text.toPlainText())
                QMessageBox.information(self, "成功", f"日志已导出到:\n{filename}")
            except Exception as e:
                QMessageBox.warning(self, "失败", f"导出失败: {e}")
    
    def clear_all_data(self):
        """清除所有认证记录"""
        reply = QMessageBox.warning(
            self, "危险操作", 
            "⚠️ 警告：此操作将删除所有认证记录！\n\n"
            "这个操作不可撤销，确定要继续吗？",
            QMessageBox.Yes | QMessageBox.No,
            QMessageBox.No
        )
        
        if reply == QMessageBox.Yes:
            # 二次确认
            confirm = QMessageBox.question(
                self, "再次确认",
                "❗ 最后确认：真的要删除所有记录吗？",
                QMessageBox.Yes | QMessageBox.No,
                QMessageBox.No
            )
            
            if confirm == QMessageBox.Yes:
                try:
                    # 删除数据库中的所有认证记录
                    cursor = self.db.conn.cursor()
                    cursor.execute("DELETE FROM auth_records")
                    deleted_count = cursor.rowcount
                    self.db.conn.commit()
                    
                    # 刷新界面
                    self.refresh_auth_table()
                    self.refresh_stats()
                    
                    QMessageBox.information(
                        self, "完成", 
                        f"✅ 已删除 {deleted_count} 条认证记录\n\n"
                        "数据库已清空"
                    )
                    self.append_log(f"[系统] 已清除 {deleted_count} 条认证记录")
                    
                except Exception as e:
                    QMessageBox.critical(self, "错误", f"删除失败: {e}")
    
    # ========== 认证事件处理 ==========
    
    def on_auth_event(self, event: AuthEvent):
        """处理认证事件"""
        # 调试：打印事件类型
        print(f"[DEBUG] on_auth_event: type={event.event_type}, decision={event.decision}, score={event.fusion_score}")
        
        # 更新融合得分显示
        self.score_label.setText(f"融合得分: {event.fusion_score:.2%}")
        
        # 更新决策显示
        decision_text = {
            'GRANT': '✅ 授权通过',
            'DENY': '❌ 拒绝访问',
            'NONE': '⏳ 继续认证'
        }.get(event.decision, event.decision)
        
        decision_color = {
            'GRANT': 'green',
            'DENY': 'red',
            'NONE': 'orange'
        }.get(event.decision, 'black')
        
        self.decision_label.setText(f"决策: {decision_text}")
        self.decision_label.setStyleSheet(f"color: {decision_color}; font-weight: bold;")
        
        # 添加到实时日志
        auth_type_text = {
            'fingerprint': '指纹',
            'nfc': 'NFC',
            'pin': 'PIN',
            'decision': '🎯最终决策'
        }.get(event.event_type, event.event_type)
        
        result_text = '✓成功' if event.result else '✗失败'
        log_msg = f"[{event.timestamp.strftime('%H:%M:%S')}] 用户{event.user_id} | {auth_type_text}认证 | {result_text} | 置信度{event.confidence:.0%} | {decision_text}"
        
        self.log_text.append(log_msg)
        
        # 自动滚动到最新
        cursor = self.log_text.textCursor()
        cursor.movePosition(cursor.End)
        self.log_text.setTextCursor(cursor)
        
        # 保存到数据库
        self.db.add_auth_log(
            event.user_id,
            event.event_type,
            event.result,
            event.confidence,
            event.fusion_score,
            event.decision
        )
        
        # 刷新表格
        self.refresh_auth_table()
    
    def refresh_auth_table(self):
        """刷新认证记录表格"""
        logs = self.db.get_recent_logs(50)
        self.auth_table.setRowCount(len(logs))
        
        for i, log in enumerate(logs):
            self.auth_table.setItem(i, 0, QTableWidgetItem(log.timestamp.strftime('%H:%M:%S')))
            self.auth_table.setItem(i, 1, QTableWidgetItem(str(log.user_id)))
            
            auth_type_text = {
                'fingerprint': '指纹',
                'nfc': 'NFC',
                'pin': 'PIN',
                'decision': '🎯决策'
            }.get(log.auth_type, log.auth_type)
            auth_type_item = QTableWidgetItem(auth_type_text)
            
            # 高亮显示decision类型的记录
            if log.auth_type == 'decision':
                auth_type_item.setBackground(QColor(70, 130, 180, 50))  # 半透明蓝色背景
                auth_type_item.setForeground(QColor(100, 180, 255))  # 亮蓝色字体
            
            self.auth_table.setItem(i, 2, auth_type_item)
            
            result_item = QTableWidgetItem('成功' if log.result else '失败')
            result_item.setForeground(QColor('green' if log.result else 'red'))
            self.auth_table.setItem(i, 3, result_item)
            
            self.auth_table.setItem(i, 4, QTableWidgetItem(f"{log.confidence:.2f}"))
            self.auth_table.setItem(i, 5, QTableWidgetItem(f"{log.fusion_score:.2f}"))
            self.auth_table.setItem(i, 6, QTableWidgetItem(log.decision))
    
    # ========== 远程控制 ==========
    
    def remote_unlock(self):
        """远程开门"""
        if self.protocol.remote_unlock():
            QMessageBox.information(self, "成功", "远程开门命令已发送")
        else:
            QMessageBox.warning(self, "失败", "发送失败，请检查连接")
    
    def emergency_lock(self):
        """紧急锁定"""
        reply = QMessageBox.question(
            self, "确认", "确定要紧急锁定吗？",
            QMessageBox.Yes | QMessageBox.No
        )
        if reply == QMessageBox.Yes:
            if self.protocol.emergency_lock():
                QMessageBox.information(self, "成功", "紧急锁定命令已发送")
            else:
                QMessageBox.warning(self, "失败", "发送失败，请检查连接")
    
    def reset_fusion(self):
        """重置融合引擎"""
        if self.protocol.reset_fusion():
            self.score_label.setText("融合得分: --")
            self.decision_label.setText("决策: --")
            self.append_log("[系统] 融合引擎已重置")
    
    def sync_time(self):
        """同步RTC时间"""
        timestamp = int(datetime.now().timestamp())
        if self.protocol.sync_time(timestamp):
            QMessageBox.information(self, "成功", f"时间已同步: {datetime.now()}")
        else:
            QMessageBox.warning(self, "失败", "同步失败，请检查连接")
    
    def apply_fusion_params(self):
        """应用融合参数到STM32"""
        if not self.protocol.connected:
            QMessageBox.warning(self, "错误", "未连接到ESP32，无法同步参数")
            return
        
        # 收集参数
        params = {
            'threshold_grant': self.grant_spin.value(),
            'threshold_deny': self.deny_spin.value(),
            'weight_fingerprint': self.fp_weight_spin.value(),
            'weight_nfc': self.nfc_weight_spin.value(),
            'weight_pin': self.pin_weight_spin.value(),
        }
        
        # 发送参数到STM32
        success_count = 0
        failed_params = []
        
        for param, value in params.items():
            if self.protocol.set_fusion_param(param, value):
                success_count += 1
                self.append_log(f"[配置] {param} = {value:.2f}")
            else:
                failed_params.append(param)
        
        # 保存到本地配置文件
        if success_count > 0:
            self.config.set('Fusion', 'threshold_grant', str(params['threshold_grant']))
            self.config.set('Fusion', 'threshold_deny', str(params['threshold_deny']))
            self.config.set('Fusion', 'weight_fingerprint', str(params['weight_fingerprint']))
            self.config.set('Fusion', 'weight_nfc', str(params['weight_nfc']))
            self.config.set('Fusion', 'weight_pin', str(params['weight_pin']))
            
            with open('config.ini', 'w', encoding='utf-8') as f:
                self.config.write(f)
        
        # 显示结果
        if success_count == len(params):
            QMessageBox.information(self, "成功", 
                f"✅ 所有参数已同步到STM32\n\n"
                f"授权阈值: {params['threshold_grant']:.2f}\n"
                f"拒绝阈值: {params['threshold_deny']:.2f}\n"
                f"指纹权重: {params['weight_fingerprint']:.2f}\n"
                f"NFC权重: {params['weight_nfc']:.2f}\n"
                f"PIN权重: {params['weight_pin']:.2f}")
        elif success_count > 0:
            QMessageBox.warning(self, "部分成功", 
                f"⚠️ {success_count}/{len(params)} 个参数同步成功\n\n"
                f"失败的参数: {', '.join(failed_params)}")
        else:
            QMessageBox.critical(self, "失败", 
                "❌ 所有参数同步失败，请检查连接")
    
    def query_device_config(self):
        """查询设备当前配置"""
        if not self.protocol.connected:
            QMessageBox.warning(self, "错误", "未连接到ESP32，无法查询配置")
            return
        
        # 发送查询命令
        if self.protocol.send_raw("GET_CONFIG\r\n"):
            self.append_log("[查询] 已发送配置查询命令，等待设备响应...")
            QMessageBox.information(self, "提示", 
                "✅ 已发送查询命令\n\n"
                "请查看日志窗口，设备会返回当前配置信息")
        else:
            QMessageBox.warning(self, "失败", "发送查询命令失败")
    
    # ========== 系统配置 ==========
    
    def set_wifi_config(self):
        """设置WiFi配置"""
        if not self.protocol.connected:
            QMessageBox.warning(self, "错误", "未连接到ESP32")
            return
        
        ssid = self.wifi_ssid_input.text().strip()
        password = self.wifi_password_input.text()
        
        if not ssid:
            QMessageBox.warning(self, "错误", "请输入WiFi名称")
            return
        
        if len(password) < 8 or len(password) > 63:
            QMessageBox.warning(self, "错误", "WiFi密码必须为8-63个字符")
            return
        
        # 确认对话框
        reply = QMessageBox.question(
            self, "确认操作",
            f"确定要设置WiFi配置吗？\n\n"
            f"SSID: {ssid}\n"
            f"密码: {'*' * len(password)}\n\n"
            f"⚠️ 修改后需要重启ESP32才能生效",
            QMessageBox.Yes | QMessageBox.No
        )
        
        if reply == QMessageBox.No:
            return
        
        if self.protocol.set_wifi(ssid, password):
            self.append_log(f"[系统] 已发送WiFi配置: SSID={ssid}")
            QMessageBox.information(
                self, "成功",
                f"✅ WiFi配置已保存\n\n"
                f"SSID: {ssid}\n\n"
                f"请点击「重启ESP32」按钮使配置生效"
            )
        else:
            QMessageBox.warning(self, "失败", "发送WiFi配置失败")
    
    def get_wifi_config(self):
        """查询WiFi配置"""
        if not self.protocol.connected:
            QMessageBox.warning(self, "错误", "未连接到ESP32")
            return
        
        if self.protocol.get_wifi():
            self.append_log("[系统] 已发送WiFi查询命令")
            QMessageBox.information(
                self, "提示",
                "✅ 已发送查询命令\n\n"
                "请查看日志窗口，ESP32会返回WiFi配置信息"
            )
        else:
            QMessageBox.warning(self, "失败", "发送查询命令失败")
    
    def get_esp_status(self):
        """查询ESP32状态"""
        if not self.protocol.connected:
            QMessageBox.warning(self, "错误", "未连接到ESP32")
            return
        
        if self.protocol.get_esp_status():
            self.append_log("[系统] 已发送ESP32状态查询命令")
            QMessageBox.information(
                self, "提示",
                "✅ 已发送查询命令\n\n"
                "请查看日志窗口查看ESP32详细状态"
            )
        else:
            QMessageBox.warning(self, "失败", "发送查询命令失败")
    
    def reboot_esp32(self):
        """重启ESP32"""
        if not self.protocol.connected:
            QMessageBox.warning(self, "错误", "未连接到ESP32")
            return
        
        reply = QMessageBox.question(
            self, "确认操作",
            "⚠️ 确定要重启ESP32吗？\n\n"
            "重启后需要等待约5-10秒重新连接",
            QMessageBox.Yes | QMessageBox.No
        )
        
        if reply == QMessageBox.No:
            return
        
        if self.protocol.esp_reboot():
            self.append_log("[系统] ⚠️ ESP32正在重启...")
            QMessageBox.information(
                self, "重启中",
                "✅ ESP32正在重启\n\n"
                "请等待5-10秒后重新连接"
            )
        else:
            QMessageBox.warning(self, "失败", "发送重启命令失败")
    
    def esp_factory_reset(self):
        """ESP32恢复出厂设置"""
        if not self.protocol.connected:
            QMessageBox.warning(self, "错误", "未连接到ESP32")
            return
        
        reply = QMessageBox.critical(
            self, "⚠️ 危险操作",
            "⛔ 此操作将清除ESP32的所有配置！\n\n"
            "包括：\n"
            "• WiFi配置\n"
            "• 所有NVS存储的数据\n\n"
            "⚠️ 确定要继续吗？",
            QMessageBox.Yes | QMessageBox.No
        )
        
        if reply == QMessageBox.No:
            return
        
        # 二次确认
        reply2 = QMessageBox.warning(
            self, "⚠️ 最后确认",
            "❗ 最后一次确认\n\n"
            "恢复出厂后ESP32将立即重启\n"
            "所有配置将被清除且无法恢复\n\n"
            "真的要继续吗？",
            QMessageBox.Yes | QMessageBox.No
        )
        
        if reply2 == QMessageBox.No:
            return
        
        if self.protocol.esp_factory_reset():
            self.append_log("[系统] ⚠️ ESP32正在恢复出厂设置...")
            QMessageBox.information(
                self, "执行中",
                "✅ ESP32正在恢复出厂设置\n\n"
                "设备将在3秒后重启"
            )
        else:
            QMessageBox.warning(self, "失败", "发送恢复出厂命令失败")
    
    # ========== 统计 ==========
    
    def refresh_stats(self):
        """刷新统计（增强版）"""
        try:
            # 获取时间范围
            range_index = self.stats_range_combo.currentIndex()
            start_date = None
            end_date = None
            
            if range_index == 0:  # 今日
                start_date = datetime.now().strftime("%Y-%m-%d")
                end_date = start_date
            elif range_index == 1:  # 近7天
                start_date = (datetime.now() - timedelta(days=7)).strftime("%Y-%m-%d")
                end_date = datetime.now().strftime("%Y-%m-%d")
            elif range_index == 2:  # 近30天
                start_date = (datetime.now() - timedelta(days=30)).strftime("%Y-%m-%d")
                end_date = datetime.now().strftime("%Y-%m-%d")
            elif range_index == 3:  # 本月
                start_date = datetime.now().strftime("%Y-%m-01")
                end_date = datetime.now().strftime("%Y-%m-%d")
            elif range_index == 4:  # 全部
                start_date = None
                end_date = None
            elif range_index == 5:  # 自定义
                start_date = self.stats_start_date.date().toString("yyyy-MM-dd")
                end_date = self.stats_end_date.date().toString("yyyy-MM-dd")
            
            # 获取统计数据
            stats = self.db.get_stats_summary(start_date, end_date)
            
            # 更新统计卡片
            self.total_card.value_label.setText(str(stats['total']))
            self.success_card.value_label.setText(str(stats['success']))
            self.failed_card.value_label.setText(str(stats['total'] - stats['success']))
            
            success_rate = stats['success_rate'] * 100 if stats['total'] > 0 else 0
            self.success_rate_card.value_label.setText(f"{success_rate:.1f}%")
            
            # 更新认证方式统计
            type_text = ""
            type_map = {'fingerprint': '指纹', 'nfc': 'NFC卡', 'pin': 'PIN码'}
        for auth_type, count in stats['by_type'].items():
                type_name = type_map.get(auth_type, auth_type)
                percentage = (count / stats['total'] * 100) if stats['total'] > 0 else 0
                type_text += f"{type_name}:  {count} 次  ({percentage:.1f}%)\n"
            
            self.type_stats_label.setText(type_text if type_text else "暂无数据")
            
            # 更新用户活跃度TOP5
            top_users = self.db.get_top_active_users(5, start_date, end_date)
            user_text = ""
            for i, (user_id, name, count) in enumerate(top_users, 1):
                user_text += f"#{i}  {name} (ID:{user_id}):  {count} 次\n"
            
            self.user_stats_label.setText(user_text if user_text else "暂无数据")
            
            # 更新趋势图表
            self.update_stats_chart(start_date, end_date)
            
        except Exception as e:
            QMessageBox.warning(self, "错误", f"刷新统计失败: {e}")
    
    def update_stats_chart(self, start_date=None, end_date=None):
        """更新统计图表"""
        try:
            # 获取时间序列数据
            timeline_data = self.db.get_auth_timeline(start_date, end_date)
            
            if not timeline_data:
                self.stats_chart.clear()
                return
            
            # 解析数据
            dates = []
            counts_success = []
            counts_failed = []
            
            for date_str, success, failed in timeline_data:
                dates.append(date_str)
                counts_success.append(success)
                counts_failed.append(failed)
            
            # 清空图表
            self.stats_chart.clear()
            
            # 绘制成功和失败的趋势线
            x = list(range(len(dates)))
            
            # 成功趋势线（绿色）
            self.stats_chart.plot(x, counts_success, pen=pg.mkPen(color='g', width=2), 
                                 symbol='o', symbolSize=5, symbolBrush='g', name='成功')
            
            # 失败趋势线（红色）
            self.stats_chart.plot(x, counts_failed, pen=pg.mkPen(color='r', width=2), 
                                 symbol='x', symbolSize=5, symbolBrush='r', name='失败')
            
            # 设置X轴标签（简化显示，避免拥挤）
            x_axis = self.stats_chart.getAxis('bottom')
            if len(dates) <= 10:
                # 少于10天，显示所有日期
                x_dict = dict(enumerate(dates))
            else:
                # 多于10天，只显示部分日期
                step = len(dates) // 10
                x_dict = {i: dates[i] for i in range(0, len(dates), step)}
            
            x_axis.setTicks([list(x_dict.items())])
            
            # 添加图例
            self.stats_chart.addLegend()
            
        except Exception as e:
            print(f"[ERROR] Update chart failed: {e}")
    
    def export_to_excel(self):
        """导出数据到Excel"""
        try:
            from PyQt5.QtWidgets import QFileDialog
            
            # 弹出文件保存对话框
            filename, _ = QFileDialog.getSaveFileName(
                self, "保存Excel文件", 
                f"door_access_report_{datetime.now().strftime('%Y%m%d_%H%M%S')}.xlsx",
                "Excel Files (*.xlsx)"
            )
            
            if not filename:
                return
            
            # 获取时间范围
            range_index = self.stats_range_combo.currentIndex()
            start_date = None
            end_date = None
            
            if range_index == 0:  # 今日
                start_date = datetime.now().strftime("%Y-%m-%d")
                end_date = start_date
            elif range_index == 1:  # 近7天
                start_date = (datetime.now() - timedelta(days=7)).strftime("%Y-%m-%d")
                end_date = datetime.now().strftime("%Y-%m-%d")
            elif range_index == 2:  # 近30天
                start_date = (datetime.now() - timedelta(days=30)).strftime("%Y-%m-%d")
                end_date = datetime.now().strftime("%Y-%m-%d")
            elif range_index == 3:  # 本月
                start_date = datetime.now().strftime("%Y-%m-01")
                end_date = datetime.now().strftime("%Y-%m-%d")
            elif range_index == 4:  # 全部
                start_date = None
                end_date = None
            elif range_index == 5:  # 自定义
                start_date = self.stats_start_date.date().toString("yyyy-MM-dd")
                end_date = self.stats_end_date.date().toString("yyyy-MM-dd")
            
            # 获取认证记录
            logs = self.db.get_auth_logs(start_date, end_date)
            
            if not logs:
                QMessageBox.information(self, "提示", "没有可导出的数据")
                return
            
            # 转换为DataFrame
            df = pd.DataFrame(logs, columns=[
                'ID', '时间', '用户ID', '用户名', '认证方式', 
                '结果', '置信度', '融合分数', '决策'
            ])
            
            # 转换认证方式和结果为中文
            type_map = {'fingerprint': '指纹', 'nfc': 'NFC卡', 'pin': 'PIN码'}
            df['认证方式'] = df['认证方式'].map(type_map)
            df['结果'] = df['结果'].map({1: '成功', 0: '失败'})
            df['决策'] = df['决策'].map({'GRANT': '授权', 'DENY': '拒绝', 'NONE': '无'})
            
            # 写入Excel（使用pandas和openpyxl）
            with pd.ExcelWriter(filename, engine='openpyxl') as writer:
                # Sheet 1: 详细记录
                df.to_excel(writer, sheet_name='认证记录', index=False)
                
                # Sheet 2: 统计摘要
                stats = self.db.get_stats_summary(start_date, end_date)
                summary_data = {
                    '指标': ['总认证次数', '成功次数', '失败次数', '成功率'],
                    '值': [
                        stats['total'],
                        stats['success'],
                        stats['total'] - stats['success'],
                        f"{stats['success_rate']:.1%}"
                    ]
                }
                df_summary = pd.DataFrame(summary_data)
                df_summary.to_excel(writer, sheet_name='统计摘要', index=False)
                
                # Sheet 3: 认证方式统计
                type_stats_data = []
                for auth_type, count in stats['by_type'].items():
                    type_name = type_map.get(auth_type, auth_type)
                    percentage = (count / stats['total'] * 100) if stats['total'] > 0 else 0
                    type_stats_data.append([type_name, count, f"{percentage:.1f}%"])
                
                df_type = pd.DataFrame(type_stats_data, columns=['认证方式', '次数', '占比'])
                df_type.to_excel(writer, sheet_name='认证方式统计', index=False)
                
                # Sheet 4: 用户活跃度
                top_users = self.db.get_top_active_users(10, start_date, end_date)
                df_users = pd.DataFrame(top_users, columns=['用户ID', '用户名', '认证次数'])
                df_users.to_excel(writer, sheet_name='用户活跃度', index=False)
            
            QMessageBox.information(self, "成功", f"数据已导出到:\n{filename}")
            
        except Exception as e:
            QMessageBox.warning(self, "错误", f"导出失败: {e}")
    
    def update_status(self):
        """定时更新状态"""
        if self.protocol.connected:
            self.statusBar.showMessage(f"已连接到 {self.protocol.host}:{self.protocol.port}")
            return

        if self._manual_disconnect or not self.auto_reconnect:
            return

        reconnect_interval = self.config.getint('Network', 'reconnect_interval', fallback=5)
        now = time.time()
        if now - self._last_reconnect_attempt < reconnect_interval:
            return

        self._last_reconnect_attempt = now
        self.statusBar.showMessage("连接已断开，正在尝试自动重连...")

        self.protocol.host = self.ip_edit.text().strip()
        self.protocol.port = self.port_spin.value()
        self.protocol.connect()
    
    def closeEvent(self, event):
        """关闭窗口"""
        self.protocol.disconnect()
        self.db.close()
        event.accept()
    
    # ========== 用户管理功能 ==========
    
    def refresh_user_table(self):
        """刷新用户表格"""
        users = self.db.get_all_users()
        self.user_table.setRowCount(len(users))
        
        for i, user in enumerate(users):
            self.user_table.setItem(i, 0, QTableWidgetItem(str(user.user_id)))
            self.user_table.setItem(i, 1, QTableWidgetItem(user.name))
            self.user_table.setItem(i, 2, QTableWidgetItem(str(user.fingerprint_count)))
            self.user_table.setItem(i, 3, QTableWidgetItem(str(user.nfc_count)))
            self.user_table.setItem(i, 4, QTableWidgetItem("✓" if user.pin_set else "✗"))
            self.user_table.setItem(i, 5, QTableWidgetItem(user.created_at.strftime('%Y-%m-%d %H:%M')))
            
            last_access = user.last_access.strftime('%Y-%m-%d %H:%M') if user.last_access else "从未"
            self.user_table.setItem(i, 6, QTableWidgetItem(last_access))
    
    def add_user_dialog(self):
        """添加用户对话框"""
        from PyQt5.QtWidgets import QDialog, QFormLayout, QSpinBox, QCheckBox
        
        dialog = QDialog(self)
        dialog.setWindowTitle("添加用户")
        dialog.setModal(True)
        
        layout = QFormLayout()
        
        # 用户ID
        id_spin = QSpinBox()
        id_spin.setRange(0, 999999)
        layout.addRow("用户ID:", id_spin)
        
        # 姓名
        name_input = QLineEdit()
        layout.addRow("姓名:", name_input)
        
        # 指纹数
        fp_spin = QSpinBox()
        fp_spin.setRange(0, 10)
        layout.addRow("指纹数:", fp_spin)
        
        # NFC数
        nfc_spin = QSpinBox()
        nfc_spin.setRange(0, 10)
        layout.addRow("NFC数:", nfc_spin)
        
        # PIN
        pin_check = QCheckBox()
        layout.addRow("设置PIN:", pin_check)
        
        # 按钮
        btn_layout = QHBoxLayout()
        ok_btn = QPushButton("确定")
        cancel_btn = QPushButton("取消")
        btn_layout.addWidget(ok_btn)
        btn_layout.addWidget(cancel_btn)
        layout.addRow(btn_layout)
        
        dialog.setLayout(layout)
        
        def on_ok():
            user_id = id_spin.value()
            name = name_input.text().strip()
            
            if not name:
                QMessageBox.warning(dialog, "错误", "姓名不能为空！")
                return
            
            if self.db.add_user(user_id, name):
                # 更新用户属性
                cursor = self.db.conn.cursor()
                cursor.execute("""
                    UPDATE users SET fingerprint_count = ?, nfc_count = ?, pin_set = ?
                    WHERE user_id = ?
                """, (fp_spin.value(), nfc_spin.value(), pin_check.isChecked(), user_id))
                self.db.conn.commit()
                
                QMessageBox.information(dialog, "成功", f"用户 {name} (ID:{user_id}) 已添加！")
                self.refresh_user_table()
                dialog.accept()
            else:
                QMessageBox.warning(dialog, "错误", "用户ID已存在！")
        
        ok_btn.clicked.connect(on_ok)
        cancel_btn.clicked.connect(dialog.reject)
        
        dialog.exec_()
    
    def edit_user_dialog(self):
        """编辑用户对话框"""
        selected = self.user_table.currentRow()
        if selected < 0:
            QMessageBox.warning(self, "提示", "请先选择一个用户！")
            return
        
        user_id = int(self.user_table.item(selected, 0).text())
        user = self.db.get_user(user_id)
        
        if not user:
            QMessageBox.warning(self, "错误", "用户不存在！")
            return
        
        from PyQt5.QtWidgets import QDialog, QFormLayout, QSpinBox, QCheckBox
        
        dialog = QDialog(self)
        dialog.setWindowTitle(f"编辑用户 - {user.name}")
        dialog.setModal(True)
        
        layout = QFormLayout()
        
        # 用户ID（不可修改）
        id_label = QLabel(str(user.user_id))
        layout.addRow("用户ID:", id_label)
        
        # 姓名
        name_input = QLineEdit(user.name)
        layout.addRow("姓名:", name_input)
        
        # 指纹数
        fp_spin = QSpinBox()
        fp_spin.setRange(0, 10)
        fp_spin.setValue(user.fingerprint_count)
        layout.addRow("指纹数:", fp_spin)
        
        # NFC数
        nfc_spin = QSpinBox()
        nfc_spin.setRange(0, 10)
        nfc_spin.setValue(user.nfc_count)
        layout.addRow("NFC数:", nfc_spin)
        
        # PIN
        pin_check = QCheckBox()
        pin_check.setChecked(user.pin_set)
        layout.addRow("设置PIN:", pin_check)
        
        # 按钮
        btn_layout = QHBoxLayout()
        ok_btn = QPushButton("保存")
        cancel_btn = QPushButton("取消")
        btn_layout.addWidget(ok_btn)
        btn_layout.addWidget(cancel_btn)
        layout.addRow(btn_layout)
        
        dialog.setLayout(layout)
        
        def on_ok():
            name = name_input.text().strip()
            if not name:
                QMessageBox.warning(dialog, "错误", "姓名不能为空！")
                return
            
            cursor = self.db.conn.cursor()
            cursor.execute("""
                UPDATE users SET name = ?, fingerprint_count = ?, nfc_count = ?, pin_set = ?
                WHERE user_id = ?
            """, (name, fp_spin.value(), nfc_spin.value(), pin_check.isChecked(), user.user_id))
            self.db.conn.commit()
            
            QMessageBox.information(dialog, "成功", "用户信息已更新！")
            self.refresh_user_table()
            dialog.accept()
        
        ok_btn.clicked.connect(on_ok)
        cancel_btn.clicked.connect(dialog.reject)
        
        dialog.exec_()
    
    def delete_user_dialog(self):
        """删除用户对话框"""
        selected = self.user_table.currentRow()
        if selected < 0:
            QMessageBox.warning(self, "提示", "请先选择一个用户！")
            return
        
        user_id = int(self.user_table.item(selected, 0).text())
        name = self.user_table.item(selected, 1).text()
        
        reply = QMessageBox.question(
            self, "确认删除",
            f"确定要删除用户 {name} (ID:{user_id}) 吗？\n这将同时删除该用户的所有认证记录！",
            QMessageBox.Yes | QMessageBox.No
        )
        
        if reply == QMessageBox.Yes:
            # 删除用户的认证记录
            cursor = self.db.conn.cursor()
            cursor.execute("DELETE FROM auth_logs WHERE user_id = ?", (user_id,))
            
            # 删除用户
            if self.db.delete_user(user_id):
                QMessageBox.information(self, "成功", "用户已删除！")
                self.refresh_user_table()
                self.refresh_auth_table()
            else:
                QMessageBox.warning(self, "错误", "删除失败！")
    
    def view_user_history(self):
        """查看用户认证历史"""
        selected = self.user_table.currentRow()
        if selected < 0:
            QMessageBox.warning(self, "提示", "请先选择一个用户！")
            return
        
        user_id = int(self.user_table.item(selected, 0).text())
        name = self.user_table.item(selected, 1).text()
        
        logs = self.db.get_logs_by_user(user_id, limit=100)
        
        from PyQt5.QtWidgets import QDialog
        
        dialog = QDialog(self)
        dialog.setWindowTitle(f"{name} (ID:{user_id}) 的认证记录")
        dialog.setGeometry(200, 200, 900, 500)
        
        layout = QVBoxLayout()
        
        # 统计信息
        total = len(logs)
        success = sum(1 for log in logs if log.result)
        rate = (success / total * 100) if total > 0 else 0
        
        stats_label = QLabel(f"总计: {total} 次 | 成功: {success} 次 | 成功率: {rate:.1f}%")
        stats_label.setFont(QFont("Arial", 12, QFont.Bold))
        layout.addWidget(stats_label)
        
        # 日志表格
        table = QTableWidget()
        table.setColumnCount(6)
        table.setHorizontalHeaderLabels(["时间", "认证方式", "结果", "置信度", "融合分数", "决策"])
        table.setRowCount(len(logs))
        
        for i, log in enumerate(logs):
            table.setItem(i, 0, QTableWidgetItem(log.timestamp.strftime('%Y-%m-%d %H:%M:%S')))
            table.setItem(i, 1, QTableWidgetItem(log.auth_type))
            
            result_item = QTableWidgetItem("✓ 成功" if log.result else "✗ 失败")
            result_item.setForeground(QColor("#30D158" if log.result else "#FF453A"))
            table.setItem(i, 2, result_item)
            
            table.setItem(i, 3, QTableWidgetItem(f"{log.confidence:.2f}"))
            table.setItem(i, 4, QTableWidgetItem(f"{log.fusion_score:.2f}"))
            table.setItem(i, 5, QTableWidgetItem(log.decision))
        
        header = table.horizontalHeader()
        header.setSectionResizeMode(0, QHeaderView.ResizeToContents)
        header.setSectionResizeMode(1, QHeaderView.ResizeToContents)
        header.setSectionResizeMode(2, QHeaderView.ResizeToContents)
        header.setSectionResizeMode(3, QHeaderView.ResizeToContents)
        header.setSectionResizeMode(4, QHeaderView.ResizeToContents)
        header.setSectionResizeMode(5, QHeaderView.Stretch)
        
        layout.addWidget(table)
        
        close_btn = QPushButton("关闭")
        close_btn.clicked.connect(dialog.accept)
        layout.addWidget(close_btn)
        
        dialog.setLayout(layout)
        dialog.exec_()
    
    def import_users_from_csv(self):
        """从CSV导入用户"""
        from PyQt5.QtWidgets import QFileDialog
        import csv
        
        file_path, _ = QFileDialog.getOpenFileName(
            self, "选择CSV文件", "", "CSV Files (*.csv);;All Files (*)"
        )
        
        if not file_path:
            return
        
        try:
            with open(file_path, 'r', encoding='utf-8-sig') as f:
                reader = csv.DictReader(f)
                imported = 0
                errors = []
                
                for row in reader:
                    try:
                        user_id = int(row['user_id'])
                        name = row['name']
                        
                        if self.db.add_user(user_id, name):
                            # 更新额外信息
                            fp_count = int(row.get('fingerprint_count', 0))
                            nfc_count = int(row.get('nfc_count', 0))
                            pin_set = row.get('pin_set', '0') in ['1', 'true', 'True', 'yes']
                            
                            cursor = self.db.conn.cursor()
                            cursor.execute("""
                                UPDATE users SET fingerprint_count = ?, nfc_count = ?, pin_set = ?
                                WHERE user_id = ?
                            """, (fp_count, nfc_count, pin_set, user_id))
                            self.db.conn.commit()
                            
                            imported += 1
                        else:
                            errors.append(f"ID {user_id} 已存在")
                    except Exception as e:
                        errors.append(f"行错误: {str(e)}")
            
            self.refresh_user_table()
            
            msg = f"成功导入 {imported} 个用户！"
            if errors:
                msg += f"\n\n错误:\n" + "\n".join(errors[:10])
                if len(errors) > 10:
                    msg += f"\n... 还有 {len(errors)-10} 个错误"
            
            QMessageBox.information(self, "导入完成", msg)
        
        except Exception as e:
            QMessageBox.critical(self, "导入失败", f"错误: {str(e)}")
    
    def export_users_to_csv(self):
        """导出用户到CSV"""
        from PyQt5.QtWidgets import QFileDialog
        import csv
        
        file_path, _ = QFileDialog.getSaveFileName(
            self, "保存CSV文件", "users.csv", "CSV Files (*.csv);;All Files (*)"
        )
        
        if not file_path:
            return
        
        try:
            users = self.db.get_all_users()
            
            with open(file_path, 'w', encoding='utf-8-sig', newline='') as f:
                writer = csv.writer(f)
                writer.writerow(['user_id', 'name', 'fingerprint_count', 'nfc_count', 'pin_set', 'created_at', 'last_access'])
                
                for user in users:
                    writer.writerow([
                        user.user_id,
                        user.name,
                        user.fingerprint_count,
                        user.nfc_count,
                        1 if user.pin_set else 0,
                        user.created_at.strftime('%Y-%m-%d %H:%M:%S'),
                        user.last_access.strftime('%Y-%m-%d %H:%M:%S') if user.last_access else ''
                    ])
            
            QMessageBox.information(self, "导出成功", f"已导出 {len(users)} 个用户到:\n{file_path}")
        
        except Exception as e:
            QMessageBox.critical(self, "导出失败", f"错误: {str(e)}")
    
    # ========== 配置备份/恢复功能 ==========
    
    def backup_config_to_file(self):
        """备份配置到文件"""
        from PyQt5.QtWidgets import QFileDialog
        import json
        
        file_path, _ = QFileDialog.getSaveFileName(
            self, "保存配置备份", f"config_backup_{datetime.now().strftime('%Y%m%d_%H%M%S')}.json",
            "JSON Files (*.json);;All Files (*)"
        )
        
        if not file_path:
            return
        
        try:
            config_data = {
                'fusion_params': {
                    'threshold_grant': self.grant_spin.value(),
                    'threshold_deny': self.deny_spin.value(),
                    'weight_fingerprint': self.fp_weight_spin.value(),
                    'weight_nfc': self.nfc_weight_spin.value(),
                    'weight_pin': self.pin_weight_spin.value()
                },
                'network': {
                    'esp32_ip': self.config.get('Network', 'esp32_ip'),
                    'port': self.config.getint('Network', 'port')
                },
                'timestamp': datetime.now().isoformat(),
                'version': '1.0'
            }
            
            with open(file_path, 'w', encoding='utf-8') as f:
                json.dump(config_data, f, indent=4, ensure_ascii=False)
            
            QMessageBox.information(self, "备份成功", f"配置已备份到:\n{file_path}")
        
        except Exception as e:
            QMessageBox.critical(self, "备份失败", f"错误: {str(e)}")
    
    def restore_config_from_file(self):
        """从文件恢复配置"""
        from PyQt5.QtWidgets import QFileDialog
        import json
        
        file_path, _ = QFileDialog.getOpenFileName(
            self, "选择配置文件", "", "JSON Files (*.json);;All Files (*)"
        )
        
        if not file_path:
            return
        
        try:
            with open(file_path, 'r', encoding='utf-8') as f:
                config_data = json.load(f)
            
            # 恢复融合参数
            params = config_data.get('fusion_params', {})
            self.grant_spin.setValue(params.get('threshold_grant', 0.45))
            self.deny_spin.setValue(params.get('threshold_deny', 0.20))
            self.fp_weight_spin.setValue(params.get('weight_fingerprint', 0.50))
            self.nfc_weight_spin.setValue(params.get('weight_nfc', 0.35))
            self.pin_weight_spin.setValue(params.get('weight_pin', 0.15))
            
            QMessageBox.information(self, "恢复成功", f"配置已从备份恢复！\n备份时间: {config_data.get('timestamp', '未知')}")
        
        except Exception as e:
            QMessageBox.critical(self, "恢复失败", f"错误: {str(e)}")
    
    def backup_database(self):
        """备份数据库"""
        from PyQt5.QtWidgets import QFileDialog
        import shutil
        
        file_path, _ = QFileDialog.getSaveFileName(
            self, "保存数据库备份", f"db_backup_{datetime.now().strftime('%Y%m%d_%H%M%S')}.db",
            "Database Files (*.db);;All Files (*)"
        )
        
        if not file_path:
            return
        
        try:
            shutil.copy2(self.db.db_file, file_path)
            QMessageBox.information(self, "备份成功", f"数据库已备份到:\n{file_path}")
        
        except Exception as e:
            QMessageBox.critical(self, "备份失败", f"错误: {str(e)}")


def main():
    """主函数"""
    app = QApplication(sys.argv)
    app.setStyle('Fusion')  # 使用Fusion样式
    
    window = DoorAccessGUI()
    window.show()
    
    # 启动时刷新数据
    window.refresh_auth_table()
    window.refresh_stats()
    
    sys.exit(app.exec_())


if __name__ == "__main__":
    main()

