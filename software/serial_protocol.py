"""
门禁系统 - 通信协议模块

负责与ESP32网关进行TCP通信，并解析STM32透传的数据。

主要功能:
- TCP客户端连接管理
- 异步数据接收
- 协议解析(认证事件、心跳包)
- 命令封装和发送

作者: AI Assistant
版本: v1.2
日期: 2025-11-08
"""

from __future__ import annotations

import socket
import threading
from dataclasses import dataclass
from datetime import datetime
from typing import Callable, Optional

# ==================== 配置常量 ====================

RECV_BUFFER_SIZE = 4096  # 接收缓冲区大小
CONNECT_TIMEOUT = 5      # 连接超时(秒)
READ_TIMEOUT = 1.0       # 读取超时(秒)


# ==================== 数据结构 ====================

@dataclass
class AuthEvent:
    """
    认证事件数据类
    
    Attributes:
        timestamp: 事件时间戳
        event_type: 认证类型('fingerprint', 'nfc', 'pin')
        user_id: 用户ID
        result: 认证结果(True=成功, False=失败)
        confidence: 单因素置信度(0.0-1.0)
        fusion_score: 融合评分(0.0-1.0)
        decision: 融合决策('GRANT', 'DENY', 'NONE')
    """
    timestamp: datetime
    event_type: str
    user_id: int
    result: bool
    confidence: float
    fusion_score: float
    decision: str


# ==================== 通信协议类 ====================

class DoorProtocol:
    """
    ESP32网关通信协议
    
    实现TCP客户端功能，与ESP32网关建立连接，发送控制命令，
    接收并解析来自STM32的认证事件和状态信息。
    
    使用方法:
        >>> protocol = DoorProtocol("172.20.10.2", 8080)
        >>> protocol.on_log = print
        >>> protocol.on_auth_event = handle_auth
        >>> protocol.connect()
        >>> protocol.remote_unlock()
        >>> protocol.disconnect()
    """

    def __init__(self, host: str, port: int):
        """
        初始化协议实例
        
        Args:
            host: ESP32网关IP地址
            port: TCP端口号(默认8080)
        """
        self.host = host
        self.port = port

        self.socket: Optional[socket.socket] = None
        self.connected: bool = False

        self._lock = threading.Lock()
        self._stop_event = threading.Event()
        self._recv_thread: Optional[threading.Thread] = None
        self._last_heartbeat: Optional[datetime] = None

        # ========== 回调接口 ==========
        self.on_connect: Optional[Callable[[], None]] = None
        self.on_disconnect: Optional[Callable[[], None]] = None
        self.on_auth_event: Optional[Callable[[AuthEvent], None]] = None
        self.on_log: Optional[Callable[[str], None]] = None

    # ==================== 公开接口 ====================

    def connect(self) -> bool:
        """
        同步连接到ESP32网关
        
        Returns:
            bool: 连接成功返回True，否则返回False
        """
        self._log(f"正在连接 {self.host}:{self.port}...", level="INFO")
        self._handle_disconnect(notify=False)

        try:
            sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
            sock.settimeout(CONNECT_TIMEOUT)
            sock.connect((self.host, self.port))
            sock.settimeout(READ_TIMEOUT)
        except OSError as exc:
            self._log(f"连接失败: {exc}", level="ERROR")
            self._handle_disconnect(notify=True)
            return False

        with self._lock:
            self.socket = sock
            self.connected = True
            self._stop_event.clear()

        self._start_receiver()

        self._log(f"已连接到 {self.host}:{self.port}", level="OK")
        if self.on_connect:
            self.on_connect()
        return True

    def disconnect(self):
        """主动断开连接"""

        self._log("正在断开连接...", level="INFO")
        self._handle_disconnect(notify=True)

    def send_command(self, cmd: str) -> bool:
        """
        发送命令到STM32(经由ESP32转发)
        
        Args:
            cmd: 命令字符串(不含换行符)
            
        Returns:
            bool: 发送成功返回True，否则返回False
        """
        payload = (cmd + "\n").encode("utf-8")

        with self._lock:
            sock = self.socket

        if not sock or not self.connected:
            self._log("未连接，无法发送命令", level="ERROR")
            return False

        try:
            sock.sendall(payload)
            self._log(f"已发送命令: {cmd}", level="INFO")
            return True
        except OSError as exc:
            self._log(f"发送失败: {exc}", level="ERROR")
            self._handle_disconnect(notify=True)
            return False

    # ==================== 命令封装 ====================

    def remote_unlock(self) -> bool:
        """远程开门"""
        return self.send_command("UNLOCK")

    def emergency_lock(self) -> bool:
        """紧急锁定"""
        return self.send_command("LOCK")

    def reset_fusion(self) -> bool:
        """重置融合状态"""
        return self.send_command("RESET_FUSION")

    def sync_time(self, timestamp: int) -> bool:
        """同步时间"""
        return self.send_command(f"SYNC_TIME|{timestamp}")

    def set_fusion_param(self, param: str, value: float) -> bool:
        """
        设置融合参数
        
        Args:
            param: 参数名(如'weight_fingerprint', 'threshold_grant')
            value: 参数值
            
        Returns:
            bool: 发送成功返回True
        """
        return self.send_command(f"SET_PARAM:{param}={value}")
    
    def set_wifi(self, ssid: str, password: str) -> bool:
        """
        设置WiFi配置(ESP32专属)
        
        Args:
            ssid: WiFi名称
            password: WiFi密码
            
        Returns:
            bool: 发送成功返回True
        """
        return self.send_command(f"SET_WIFI:{ssid},{password}")
    
    def get_wifi(self) -> bool:
        """查询WiFi配置(ESP32专属)"""
        return self.send_command("GET_WIFI")
    
    def esp_reboot(self) -> bool:
        """重启ESP32"""
        return self.send_command("ESP_REBOOT")
    
    def get_esp_status(self) -> bool:
        """查询ESP32状态"""
        return self.send_command("GET_ESP_STATUS")
    
    def esp_factory_reset(self) -> bool:
        """ESP32恢复出厂设置"""
        return self.send_command("ESP_FACTORY_RESET")
    
    def send_raw(self, data: str) -> bool:
        """
        发送原始数据(不自动添加换行符)
        
        Args:
            data: 原始数据字符串
            
        Returns:
            bool: 发送成功返回True
        """
        with self._lock:
            sock = self.socket
        
        if not sock or not self.connected:
            self._log("未连接，无法发送数据", level="ERROR")
            return False
        
        try:
            sock.sendall(data.encode("utf-8"))
            return True
        except Exception as e:
            self._log(f"发送失败: {e}", level="ERROR")
            return False

    # ==================== 内部实现 ====================

    def _start_receiver(self):
        """启动接收线程"""
        if self._recv_thread and self._recv_thread.is_alive():
            return

        self._recv_thread = threading.Thread(
            target=self._receive_loop,
            name="DoorProtocolRecv",
            daemon=True,
        )
        self._recv_thread.start()

    def _receive_loop(self):
        """接收循环(运行在独立线程)"""
        buffer = ""

        while not self._stop_event.is_set():
            with self._lock:
                sock = self.socket

            if not sock:
                break

            try:
                chunk = sock.recv(RECV_BUFFER_SIZE)
            except socket.timeout:
                continue
            except OSError as exc:
                self._log(f"接收错误: {exc}", level="ERROR")
                break

            if not chunk:
                self._log("远端关闭了连接", level="WARN")
                break

            buffer += chunk.decode("utf-8", errors="ignore")

            # 按行解析
            while "\n" in buffer:
                line, buffer = buffer.split("\n", 1)
                line = line.strip()
                if not line:
                    continue
                self._handle_line(line)

        self._handle_disconnect(notify=True)

    def _handle_line(self, line: str):
        """处理接收到的单行数据"""
        # 心跳包
        if line == "HEARTBEAT":
            self._last_heartbeat = datetime.now()
            self._log("📡 心跳包", level="INFO")
            return

        # 认证事件
        if line.startswith("AUTH|"):
            self._handle_auth(line)
            return

        # 融合决策
        if line.startswith("DECISION|"):
            self._handle_decision(line)
            return

        # 未识别消息
        self._log(f"收到未识别消息: {line}", level="WARN")

    def _handle_auth(self, message: str):
        """
        解析认证事件
        
        协议格式: AUTH|类型|用户ID|结果|置信度|融合分数|决策
        示例: AUTH|FP|1|1|0.95|0.67|GRANT
        """
        try:
            parts = message.split("|")
            if len(parts) < 7:
                raise ValueError("字段数量不足")

            event = AuthEvent(
                timestamp=datetime.now(),
                event_type=self._parse_auth_type(parts[1]),
                user_id=int(parts[2]),
                result=bool(int(parts[3])),
                confidence=float(parts[4]),
                fusion_score=float(parts[5]),
                decision=parts[6],
            )

            if self.on_auth_event:
                self.on_auth_event(event)

            self._log(
                f"认证事件 user={event.user_id} type={event.event_type} "
                f"result={'OK' if event.result else 'NG'}",
                level="INFO",
            )
        except Exception as exc:
            self._log(f"解析认证事件失败: {exc} | 原始: {message}", level="WARN")

    def _handle_decision(self, message: str):
        """
        解析融合决策消息
        
        协议格式: DECISION|决策|融合分数
        示例: DECISION|GRANT|0.62
        """
        try:
            parts = message.split("|")
            if len(parts) < 3:
                raise ValueError("字段数量不足")

            decision = parts[1]
            fusion_score = float(parts[2])

            # 映射决策类型到中文
            decision_map = {
                "GRANT": "授权通过",
                "DENY": "拒绝访问",
                "NONE": "继续认证"
            }
            decision_cn = decision_map.get(decision, decision)

            self._log(
                f"🎯 融合决策: {decision_cn} (分数={fusion_score:.2%})",
                level="INFO"
            )

            # 触发回调通知GUI更新
            if self.on_auth_event and decision in ["GRANT", "DENY"]:
                # 创建一个特殊的认证事件来通知决策结果
                event = AuthEvent(
                    timestamp=datetime.now(),
                    event_type="decision",
                    user_id=0,
                    result=(decision == "GRANT"),
                    confidence=fusion_score,
                    fusion_score=fusion_score,
                    decision=decision,
                )
                self.on_auth_event(event)

        except Exception as exc:
            self._log(f"解析决策消息失败: {exc} | 原始: {message}", level="WARN")

    @staticmethod
    def _parse_auth_type(type_str: str) -> str:
        """解析认证类型缩写"""
        mapping = {
            "FP": "fingerprint",
            "NFC": "nfc",
            "PIN": "pin",
        }
        return mapping.get(type_str, "unknown")

    def _handle_disconnect(self, notify: bool):
        """处理断开连接"""
        with self._lock:
            sock = self.socket
            was_connected = self.connected
            self.socket = None
            self.connected = False

        self._stop_event.set()

        # 关闭socket
        if sock:
            try:
                sock.shutdown(socket.SHUT_RDWR)
            except OSError:
                pass
            try:
                sock.close()
            except OSError:
                pass

        # 等待接收线程结束
        if (self._recv_thread and 
            self._recv_thread.is_alive() and 
            threading.current_thread() != self._recv_thread):
            self._recv_thread.join(timeout=0.5)
        self._recv_thread = None

        # 触发断开回调
        if notify and was_connected and self.on_disconnect:
            self.on_disconnect()

    def _log(self, message: str, *, level: str = "INFO"):
        """内部日志输出"""
        timestamp = datetime.now().strftime("%H:%M:%S")
        formatted = f"[{timestamp}] [{level}] {message}"
        if self.on_log:
            self.on_log(formatted)
        else:
            print(formatted)


# ==================== 导出符号 ====================

__all__ = ["DoorProtocol", "AuthEvent"]

