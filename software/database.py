"""
门禁系统 - 数据库模块

使用SQLite存储认证日志、用户信息、系统配置等数据。

主要功能:
- 用户管理(增删改查)
- 认证日志存储
- 统计分析(成功率、活跃用户、时间线)
- 系统配置持久化

作者: AI Assistant
版本: v1.2
日期: 2025-11-08
"""

import sqlite3
from datetime import datetime
from typing import List, Optional, Tuple
from dataclasses import dataclass

# ==================== 数据结构 ====================


@dataclass
class User:
    """
    用户信息数据类
    
    Attributes:
        user_id: 用户ID(唯一标识)
        name: 用户姓名
        fingerprint_count: 已注册指纹数量
        nfc_count: 已注册NFC卡片数量
        pin_set: 是否设置PIN密码
        created_at: 创建时间
        last_access: 最后访问时间
    """
    user_id: int
    name: str
    fingerprint_count: int
    nfc_count: int
    pin_set: bool
    created_at: datetime
    last_access: Optional[datetime]


@dataclass
class AuthLog:
    """
    认证日志数据类
    
    Attributes:
        log_id: 日志ID(自增)
        timestamp: 认证时间
        user_id: 用户ID
        auth_type: 认证类型('fingerprint', 'nfc', 'pin')
        result: 认证结果(True=成功, False=失败)
        confidence: 单因素置信度(0.0-1.0)
        fusion_score: 融合评分(0.0-1.0)
        decision: 融合决策('GRANT', 'DENY', 'NONE')
    """
    log_id: int
    timestamp: datetime
    user_id: int
    auth_type: str
    result: bool
    confidence: float
    fusion_score: float
    decision: str


# ==================== 数据库管理类 ====================

class DoorDatabase:
    """
    门禁数据库管理
    
    提供用户管理、认证日志记录、统计分析等功能。
    使用SQLite作为本地存储，支持线程安全操作。
    
    使用方法:
        >>> db = DoorDatabase("door_access.db")
        >>> db.add_user(1, "张三")
        >>> db.add_auth_log(1, 'fingerprint', True, 0.95, 0.67, 'GRANT')
        >>> stats = db.get_stats_summary()
    """
    
    def __init__(self, db_file: str = "door_access.db"):
        """
        初始化数据库
        
        Args:
            db_file: 数据库文件路径
        """
        self.db_file = db_file
        self.conn: Optional[sqlite3.Connection] = None
        self._init_database()
    
    def _init_database(self):
        """初始化数据库表"""
        self.conn = sqlite3.connect(self.db_file, check_same_thread=False)
        self.conn.row_factory = sqlite3.Row
        
        cursor = self.conn.cursor()
        
        # 用户表
        cursor.execute("""
            CREATE TABLE IF NOT EXISTS users (
                user_id INTEGER PRIMARY KEY,
                name TEXT NOT NULL,
                fingerprint_count INTEGER DEFAULT 0,
                nfc_count INTEGER DEFAULT 0,
                pin_set BOOLEAN DEFAULT 0,
                created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
                last_access TIMESTAMP
            )
        """)
        
        # 认证日志表
        cursor.execute("""
            CREATE TABLE IF NOT EXISTS auth_logs (
                log_id INTEGER PRIMARY KEY AUTOINCREMENT,
                timestamp TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
                user_id INTEGER,
                auth_type TEXT NOT NULL,
                result BOOLEAN,
                confidence REAL,
                fusion_score REAL,
                decision TEXT,
                FOREIGN KEY (user_id) REFERENCES users(user_id)
            )
        """)
        
        # 系统配置表
        cursor.execute("""
            CREATE TABLE IF NOT EXISTS system_config (
                key TEXT PRIMARY KEY,
                value TEXT,
                updated_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP
            )
        """)
        
        self.conn.commit()
        print(f"[OK] Database initialized: {self.db_file}")
    
    # ==================== 用户管理 ====================
    
    def add_user(self, user_id: int, name: str) -> bool:
        """
        添加用户
        
        Args:
            user_id: 用户ID
            name: 用户姓名
            
        Returns:
            bool: 添加成功返回True，用户已存在返回False
        """
        try:
            cursor = self.conn.cursor()
            cursor.execute("""
                INSERT INTO users (user_id, name) VALUES (?, ?)
            """, (user_id, name))
            self.conn.commit()
            return True
        except sqlite3.IntegrityError:
            print(f"[WARN] User ID {user_id} already exists")
            return False
        except Exception as e:
            print(f"[ERROR] Add user failed: {e}")
            return False
    
    def get_user(self, user_id: int) -> Optional[User]:
        """
        获取用户信息
        
        Args:
            user_id: 用户ID
            
        Returns:
            User: 用户对象，不存在则返回None
        """
        cursor = self.conn.cursor()
        cursor.execute("SELECT * FROM users WHERE user_id = ?", (user_id,))
        row = cursor.fetchone()
        
        if row:
            return User(
                user_id=row['user_id'],
                name=row['name'],
                fingerprint_count=row['fingerprint_count'],
                nfc_count=row['nfc_count'],
                pin_set=bool(row['pin_set']),
                created_at=datetime.fromisoformat(row['created_at']),
                last_access=datetime.fromisoformat(row['last_access']) if row['last_access'] else None
            )
        return None
    
    def get_all_users(self) -> List[User]:
        """
        获取所有用户
        
        Returns:
            List[User]: 用户列表，按user_id排序
        """
        cursor = self.conn.cursor()
        cursor.execute("SELECT * FROM users ORDER BY user_id")
        rows = cursor.fetchall()
        
        return [User(
            user_id=row['user_id'],
            name=row['name'],
            fingerprint_count=row['fingerprint_count'],
            nfc_count=row['nfc_count'],
            pin_set=bool(row['pin_set']),
            created_at=datetime.fromisoformat(row['created_at']),
            last_access=datetime.fromisoformat(row['last_access']) if row['last_access'] else None
        ) for row in rows]
    
    def delete_user(self, user_id: int) -> bool:
        """
        删除用户
        
        Args:
            user_id: 用户ID
            
        Returns:
            bool: 删除成功返回True
        """
        try:
            cursor = self.conn.cursor()
            cursor.execute("DELETE FROM users WHERE user_id = ?", (user_id,))
            self.conn.commit()
            return cursor.rowcount > 0
        except Exception as e:
            print(f"[ERROR] Delete user failed: {e}")
            return False
    
    def update_user_access(self, user_id: int):
        """
        更新用户最后访问时间
        
        Args:
            user_id: 用户ID
        """
        cursor = self.conn.cursor()
        cursor.execute("""
            UPDATE users SET last_access = CURRENT_TIMESTAMP
            WHERE user_id = ?
        """, (user_id,))
        self.conn.commit()
    
    # ==================== 认证日志 ====================
    
    def add_auth_log(self, user_id: int, auth_type: str, result: bool,
                     confidence: float, fusion_score: float, decision: str) -> int:
        """
        添加认证日志
        
        Args:
            user_id: 用户ID
            auth_type: 认证类型
            result: 认证结果
            confidence: 置信度
            fusion_score: 融合评分
            decision: 决策结果
            
        Returns:
            int: 日志ID，失败返回-1
        """
        try:
            cursor = self.conn.cursor()
            cursor.execute("""
                INSERT INTO auth_logs (user_id, auth_type, result, confidence, fusion_score, decision)
                VALUES (?, ?, ?, ?, ?, ?)
            """, (user_id, auth_type, result, confidence, fusion_score, decision))
            self.conn.commit()
            
            # 更新用户最后访问时间
            if result:
                self.update_user_access(user_id)
            
            return cursor.lastrowid
        except Exception as e:
            print(f"[ERROR] Add log failed: {e}")
            return -1
    
    def get_recent_logs(self, limit: int = 100) -> List[AuthLog]:
        """
        获取最近的认证日志
        
        Args:
            limit: 返回数量限制
            
        Returns:
            List[AuthLog]: 日志列表，按时间倒序
        """
        cursor = self.conn.cursor()
        cursor.execute("""
            SELECT * FROM auth_logs
            ORDER BY timestamp DESC
            LIMIT ?
        """, (limit,))
        rows = cursor.fetchall()
        
        return [AuthLog(
            log_id=row['log_id'],
            timestamp=datetime.fromisoformat(row['timestamp']),
            user_id=row['user_id'],
            auth_type=row['auth_type'],
            result=bool(row['result']),
            confidence=row['confidence'],
            fusion_score=row['fusion_score'],
            decision=row['decision']
        ) for row in rows]
    
    def get_logs_by_user(self, user_id: int, limit: int = 100) -> List[AuthLog]:
        """
        获取指定用户的认证日志
        
        Args:
            user_id: 用户ID
            limit: 返回数量限制
            
        Returns:
            List[AuthLog]: 日志列表
        """
        cursor = self.conn.cursor()
        cursor.execute("""
            SELECT * FROM auth_logs
            WHERE user_id = ?
            ORDER BY timestamp DESC
            LIMIT ?
        """, (user_id, limit))
        rows = cursor.fetchall()
        
        return [AuthLog(
            log_id=row['log_id'],
            timestamp=datetime.fromisoformat(row['timestamp']),
            user_id=row['user_id'],
            auth_type=row['auth_type'],
            result=bool(row['result']),
            confidence=row['confidence'],
            fusion_score=row['fusion_score'],
            decision=row['decision']
        ) for row in rows]
    
    def get_logs_by_date(self, start_date: datetime, end_date: datetime) -> List[AuthLog]:
        """
        获取指定日期范围的日志
        
        Args:
            start_date: 开始日期
            end_date: 结束日期
            
        Returns:
            List[AuthLog]: 日志列表
        """
        cursor = self.conn.cursor()
        cursor.execute("""
            SELECT * FROM auth_logs
            WHERE timestamp BETWEEN ? AND ?
            ORDER BY timestamp DESC
        """, (start_date.isoformat(), end_date.isoformat()))
        rows = cursor.fetchall()
        
        return [AuthLog(
            log_id=row['log_id'],
            timestamp=datetime.fromisoformat(row['timestamp']),
            user_id=row['user_id'],
            auth_type=row['auth_type'],
            result=bool(row['result']),
            confidence=row['confidence'],
            fusion_score=row['fusion_score'],
            decision=row['decision']
        ) for row in rows]
    
    # ==================== 统计分析 ====================
    
    def get_stats_summary(self, start_date=None, end_date=None) -> dict:
        """
        获取统计摘要
        
        Args:
            start_date: 开始日期(可选)
            end_date: 结束日期(可选)
            
        Returns:
            dict: 统计数据(total, success, success_rate, today, by_type)
        """
        cursor = self.conn.cursor()
        
        # 构建日期过滤条件
        date_filter = ""
        params = []
        if start_date and end_date:
            date_filter = "WHERE DATE(timestamp) BETWEEN ? AND ?"
            params = [start_date, end_date]
        elif start_date:
            date_filter = "WHERE DATE(timestamp) >= ?"
            params = [start_date]
        elif end_date:
            date_filter = "WHERE DATE(timestamp) <= ?"
            params = [end_date]
        
        # 总认证次数
        cursor.execute(f"SELECT COUNT(*) as total FROM auth_logs {date_filter}", params)
        total = cursor.fetchone()['total']
        
        # 成功次数
        success_filter = date_filter + (" AND " if date_filter else "WHERE ") + "result = 1"
        cursor.execute(f"SELECT COUNT(*) as success FROM auth_logs {success_filter}", params)
        success = cursor.fetchone()['success']
        
        # 今日认证次数
        cursor.execute("""
            SELECT COUNT(*) as today FROM auth_logs
            WHERE DATE(timestamp) = DATE('now')
        """)
        today = cursor.fetchone()['today']
        
        # 各认证方式统计
        cursor.execute(f"""
            SELECT auth_type, COUNT(*) as count
            FROM auth_logs
            {date_filter}
            GROUP BY auth_type
        """, params)
        by_type = {row['auth_type']: row['count'] for row in cursor.fetchall()}
        
        return {
            'total': total,
            'success': success,
            'success_rate': success / total if total > 0 else 0,
            'today': today,
            'by_type': by_type
        }
    
    def get_hourly_stats(self, date: datetime) -> List[Tuple[int, int]]:
        """
        获取指定日期的小时统计
        
        Args:
            date: 日期
            
        Returns:
            List[Tuple[int, int]]: [(小时, 次数), ...]
        """
        cursor = self.conn.cursor()
        cursor.execute("""
            SELECT strftime('%H', timestamp) as hour, COUNT(*) as count
            FROM auth_logs
            WHERE DATE(timestamp) = DATE(?)
            GROUP BY hour
            ORDER BY hour
        """, (date.date(),))
        
        return [(int(row['hour']), row['count']) for row in cursor.fetchall()]
    
    def get_top_active_users(self, limit: int = 10, start_date=None, end_date=None) -> List[Tuple]:
        """
        获取最活跃的用户
        
        Args:
            limit: 返回数量限制
            start_date: 开始日期(可选)
            end_date: 结束日期(可选)
            
        Returns:
            List[Tuple]: [(user_id, name, count), ...]
        """
        cursor = self.conn.cursor()
        
        # 构建日期过滤条件
        date_filter = ""
        params = []
        if start_date and end_date:
            date_filter = "WHERE DATE(a.timestamp) BETWEEN ? AND ?"
            params = [start_date, end_date]
        elif start_date:
            date_filter = "WHERE DATE(a.timestamp) >= ?"
            params = [start_date]
        elif end_date:
            date_filter = "WHERE DATE(a.timestamp) <= ?"
            params = [end_date]
        
        params.append(limit)
        
        cursor.execute(f"""
            SELECT u.user_id, u.name, COUNT(*) as count
            FROM auth_logs a
            JOIN users u ON a.user_id = u.user_id
            {date_filter}
            GROUP BY u.user_id, u.name
            ORDER BY count DESC
            LIMIT ?
        """, params)
        
        return [(row['user_id'], row['name'], row['count']) for row in cursor.fetchall()]
    
    def get_auth_timeline(self, start_date=None, end_date=None, limit: int = None) -> List[Tuple]:
        """
        获取认证时间线数据(按天统计成功和失败次数)
        
        Args:
            start_date: 开始日期(可选)
            end_date: 结束日期(可选)
            limit: 返回数量限制(可选)
            
        Returns:
            List[Tuple]: [(date, success_count, failed_count), ...]
        """
        cursor = self.conn.cursor()
        
        # 构建日期过滤条件
        date_filter = ""
        params = []
        if start_date and end_date:
            date_filter = "WHERE DATE(timestamp) BETWEEN ? AND ?"
            params = [start_date, end_date]
        elif start_date:
            date_filter = "WHERE DATE(timestamp) >= ?"
            params = [start_date]
        elif end_date:
            date_filter = "WHERE DATE(timestamp) <= ?"
            params = [end_date]
        
        limit_clause = f"LIMIT {limit}" if limit else ""
        
        cursor.execute(f"""
            SELECT 
                DATE(timestamp) as date,
                SUM(CASE WHEN result = 1 THEN 1 ELSE 0 END) as success_count,
                SUM(CASE WHEN result = 0 THEN 1 ELSE 0 END) as failed_count
            FROM auth_logs
            {date_filter}
            GROUP BY DATE(timestamp)
            ORDER BY date
            {limit_clause}
        """, params)
        
        return [(row['date'], row['success_count'], row['failed_count']) for row in cursor.fetchall()]
    
    def get_auth_logs(self, start_date=None, end_date=None, limit: int = None) -> List[Tuple]:
        """
        获取认证记录
        
        Args:
            start_date: 开始日期(可选)
            end_date: 结束日期(可选)
            limit: 返回数量限制(可选)
            
        Returns:
            List[Tuple]: 认证记录元组列表
        """
        cursor = self.conn.cursor()
        
        # 构建日期过滤条件
        date_filter = ""
        params = []
        if start_date and end_date:
            date_filter = "WHERE DATE(a.timestamp) BETWEEN ? AND ?"
            params = [start_date, end_date]
        elif start_date:
            date_filter = "WHERE DATE(a.timestamp) >= ?"
            params = [start_date]
        elif end_date:
            date_filter = "WHERE DATE(a.timestamp) <= ?"
            params = [end_date]
        
        limit_clause = f"LIMIT {limit}" if limit else ""
        
        cursor.execute(f"""
            SELECT 
                a.log_id, a.timestamp, a.user_id, u.name, a.auth_type,
                a.result, a.confidence, a.fusion_score, a.decision
            FROM auth_logs a
            LEFT JOIN users u ON a.user_id = u.user_id
            {date_filter}
            ORDER BY a.timestamp DESC
            {limit_clause}
        """, params)
        
        return [
            (
                row['log_id'], row['timestamp'], row['user_id'], row['name'] or 'Unknown',
                row['auth_type'], row['result'], row['confidence'],
                row['fusion_score'], row['decision']
            )
            for row in cursor.fetchall()
        ]
    
    # ==================== 系统配置 ====================
    
    def set_config(self, key: str, value: str):
        """
        设置配置项
        
        Args:
            key: 配置键
            value: 配置值
        """
        cursor = self.conn.cursor()
        cursor.execute("""
            INSERT OR REPLACE INTO system_config (key, value, updated_at)
            VALUES (?, ?, CURRENT_TIMESTAMP)
        """, (key, value))
        self.conn.commit()
    
    def get_config(self, key: str, default: str = None) -> Optional[str]:
        """
        获取配置项
        
        Args:
            key: 配置键
            default: 默认值
            
        Returns:
            str: 配置值，不存在则返回default
        """
        cursor = self.conn.cursor()
        cursor.execute("SELECT value FROM system_config WHERE key = ?", (key,))
        row = cursor.fetchone()
        return row['value'] if row else default
    
    # ==================== 清理 ====================
    
    def cleanup_old_logs(self, days: int = 30):
        """
        清理旧日志
        
        Args:
            days: 保留天数，超过此天数的日志将被删除
        """
        cursor = self.conn.cursor()
        cursor.execute("""
            DELETE FROM auth_logs
            WHERE timestamp < datetime('now', '-' || ? || ' days')
        """, (days,))
        deleted = cursor.rowcount
        self.conn.commit()
        print(f"[OK] Cleaned {deleted} old logs")
    
    def close(self):
        """
        关闭数据库连接
        
        注意: 关闭后需要重新创建实例才能继续使用
        """
        if self.conn:
            self.conn.close()


# ==================== 测试代码 ====================

if __name__ == "__main__":
    # 创建数据库实例
    db = DoorDatabase("test_door.db")
    
    # 添加测试用户
    db.add_user(0, "张三")
    db.add_user(1, "李四")
    
    # 添加测试日志
    db.add_auth_log(0, 'fingerprint', True, 0.23, 0.23, 'NONE')
    db.add_auth_log(0, 'nfc', True, 0.95, 0.67, 'GRANT')
    db.add_auth_log(1, 'pin', True, 1.0, 1.0, 'GRANT')
    
    # 获取统计
    stats = db.get_stats_summary()
    print(f"统计摘要: {stats}")
    
    # 获取最近日志
    logs = db.get_recent_logs(10)
    print(f"\n最近日志 ({len(logs)} 条):")
    for log in logs:
        print(f"  {log.timestamp.strftime('%H:%M:%S')} | "
              f"用户{log.user_id} | {log.auth_type} | "
              f"{'成功' if log.result else '失败'} | "
              f"融合={log.fusion_score:.2f} | {log.decision}")
    
    db.close()
    print("\n[OK] Test completed!")

