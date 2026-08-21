# 门禁系统上位机 - Python软件

> PyQt5图形界面应用，用于实时监控和管理智能门禁系统

<div align="center">

![Python](https://img.shields.io/badge/Python-3.9-blue)
![PyQt5](https://img.shields.io/badge/PyQt5-5.15-green)
![SQLite](https://img.shields.io/badge/SQLite-3-yellow)
![Version](https://img.shields.io/badge/Version-v2.1-red)

</div>

---

## 📖 完整文档

**请查阅：[开发手册.md](开发手册.md) - 完整的Python软件开发指南**

包含：
- 🎯 系统架构设计
- 📁 详细模块说明
- 📚 API文档
- 🔧 环境配置
- 🐛 常见问题

---

## ⚡ 30秒快速启动

### 方法1：双击启动（推荐）

```
双击：【双击我启动】.bat
```

### 方法2：命令行启动

```bash
# 确保虚拟环境已创建并激活
venv\Scripts\activate

# 启动GUI
python door_access_gui.py
```

### 方法3：调试模式

```
双击：【调试模式启动】.bat
```

---

## 🎯 核心功能

### 📊 实时监控
- ✅ 认证事件实时显示
- ✅ 系统日志输出
- ✅ 最近验证记录表格
- ✅ 清空日志/导出日志

### 🎮 远程控制
- ✅ 远程开门
- ✅ 紧急锁定
- ✅ 重置融合状态
- ✅ 时间同步

### 👤 用户管理（本地）
- ✅ 添加/编辑/删除用户
- ✅ 查看用户认证历史
- ✅ CSV批量导入/导出
- ✅ 用户列表刷新

### 📈 数据统计
- ✅ 认证成功率统计
- ✅ 各认证方式占比
- ✅ 最活跃用户排行
- ✅ 认证时间线图表
- ✅ 日期范围筛选

### ⚙️ 系统配置
- ✅ 融合参数调整
- ✅ 查询当前配置
- ✅ 配置备份/恢复
- ✅ 数据库备份

---

## 📁 项目结构

```
software/
├── door_access_gui.py      # 主GUI程序（1968行）
├── serial_protocol.py      # TCP通信协议
├── database.py             # SQLite数据库管理
├── config.ini              # 配置文件
├── door_access.db          # SQLite数据库
├── requirements.txt        # Python依赖
├── venv/                   # 虚拟环境
├── .gitignore              # Git忽略文件
├── README.md               # 本文件
├── 开发手册.md             # 完整开发手册 ⭐
├── 【双击我启动】.bat      # 快速启动脚本
├── 【调试模式启动】.bat    # 调试启动脚本
└── 用户导入示例.csv        # CSV导入模板
```

---

## 🔧 环境配置

### 依赖安装

```bash
# 确保Python 3.9+已安装
python --version

# 创建虚拟环境
python -m venv venv

# 激活虚拟环境
venv\Scripts\activate  # Windows
source venv/bin/activate  # Linux/Mac

# 安装依赖
pip install -r requirements.txt
```

### 配置文件

编辑 `config.ini`：

```ini
[Network]
esp32_ip = 172.20.10.2    # ESP32网关IP地址
port = 8080                # TCP端口
auto_reconnect = True      # 自动重连

[Database]
db_file = door_access.db   # 数据库文件路径
```

---

## 📚 相关文档

- **[【项目总览】README.md](../【项目总览】README.md)** - 整个门禁系统的总览文档
- **[开发手册.md](开发手册.md)** - 详细的Python软件开发指南 ⭐
- **[STM32开发手册](../myapp/开发手册.md)** - STM32固件开发指南
- **[ESP32开发手册](../esp32_gateway_new/开发手册.md)** - ESP32网关开发指南

---

## 🐛 常见问题

### Q1: 无法启动GUI？
**A**: 
1. 检查Python版本是否≥3.9
2. 确认已安装所有依赖：`pip install -r requirements.txt`
3. 查看调试模式输出：双击`【调试模式启动】.bat`

### Q2: 连接ESP32失败？
**A**:
1. 检查ESP32是否已连接WiFi
2. 确认ESP32 IP地址是否正确（在`config.ini`中配置）
3. 确认防火墙是否阻止端口8080

### Q3: 数据库错误？
**A**:
1. 检查`door_access.db`文件权限
2. 尝试删除数据库文件，程序会自动重建
3. 查看日志中的具体错误信息

### Q4: CSV导入失败？
**A**:
1. 确保CSV文件编码为UTF-8
2. 确认CSV格式：`user_id,name`（参考`用户导入示例.csv`）
3. 检查user_id是否重复

---

## 📄 许可证

MIT License

---

<div align="center">

Made with ❤️ by AI Assistant

</div>

