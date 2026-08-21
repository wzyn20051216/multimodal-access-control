// 全局变量
let ws = null;
let heartbeatTimer = null;
let isConnected = false;

// 页面加载完成后初始化
window.addEventListener('DOMContentLoaded', () => {
    addLog('info', '系统初始化完成');
    loadSettings();
});

// 加载保存的设置
function loadSettings() {
    const savedHost = localStorage.getItem('esp32Host');
    const savedPort = localStorage.getItem('esp32Port');
    
    if (savedHost) {
        document.getElementById('esp32Host').value = savedHost;
    }
    if (savedPort) {
        document.getElementById('esp32Port').value = savedPort;
    }
}

// 保存设置
function saveSettings() {
    const host = document.getElementById('esp32Host').value;
    const port = document.getElementById('esp32Port').value;
    
    localStorage.setItem('esp32Host', host);
    localStorage.setItem('esp32Port', port);
}

// 切换连接状态
function toggleConnection() {
    if (isConnected) {
        disconnect();
    } else {
        connect();
    }
}

// 连接到ESP32
function connect() {
    const host = document.getElementById('esp32Host').value.trim();
    const port = document.getElementById('esp32Port').value.trim();
    
    if (!host || !port) {
        addLog('error', '请填写ESP32 IP地址和端口');
        return;
    }
    
    saveSettings();
    
    addLog('info', `正在连接到 ${host}:${port}...`);
    
    try {
        ws = new WebSocket(`ws://${host}:${port}`);
        
        ws.onopen = () => {
            isConnected = true;
            updateConnectionStatus(true);
            addLog('success', '已连接到ESP32');
            enableControls(true);
            startHeartbeat();
        };
        
        ws.onmessage = (event) => {
            handleMessage(event.data);
        };
        
        ws.onerror = (error) => {
            addLog('error', '连接错误');
            console.error('WebSocket error:', error);
        };
        
        ws.onclose = () => {
            isConnected = false;
            updateConnectionStatus(false);
            addLog('warning', '连接已断开');
            enableControls(false);
            stopHeartbeat();
        };
        
    } catch (error) {
        addLog('error', `连接失败: ${error.message}`);
    }
}

// 断开连接
function disconnect() {
    if (ws) {
        ws.close();
        ws = null;
    }
    stopHeartbeat();
    isConnected = false;
    updateConnectionStatus(false);
    enableControls(false);
    addLog('info', '已手动断开连接');
}

// 更新连接状态显示
function updateConnectionStatus(connected) {
    const statusBadge = document.getElementById('connectionStatus');
    const connectBtn = document.getElementById('connectBtn');
    const connectBtnText = document.getElementById('connectBtnText');
    
    if (connected) {
        statusBadge.innerHTML = '<span class="status-dot online"></span><span>已连接</span>';
        connectBtn.classList.remove('btn-primary');
        connectBtn.classList.add('btn-danger');
        connectBtnText.textContent = '断开';
    } else {
        statusBadge.innerHTML = '<span class="status-dot offline"></span><span>未连接</span>';
        connectBtn.classList.remove('btn-danger');
        connectBtn.classList.add('btn-primary');
        connectBtnText.textContent = '连接';
    }
}

// 启用/禁用控制按钮
function enableControls(enabled) {
    const controls = [
        'unlockBtn', 'lockBtn', 'resetBtn', 
        'syncBtn', 'setParamBtn'
    ];
    
    controls.forEach(id => {
        const btn = document.getElementById(id);
        if (btn) {
            btn.disabled = !enabled;
        }
    });
}

// 发送命令
function sendCommand(command, param = null) {
    if (!isConnected || !ws) {
        addLog('error', '未连接到ESP32');
        return;
    }
    
    let message = command;
    if (param) {
        message += `|${param}`;
    }
    message += '\n';
    
    try {
        ws.send(message);
        
        // 根据命令类型显示不同的日志
        const commandNames = {
            'UNLOCK': '🔓 远程开门',
            'LOCK': '🔒 紧急锁定',
            'RESET_FUSION': '🔄 重置融合引擎',
            'SYNC_TIME': '⏰ 同步时间',
            'SET_PARAM': '⚙️ 设置参数'
        };
        
        const commandName = commandNames[command] || command;
        addLog('info', `发送命令: ${commandName}`);
        
    } catch (error) {
        addLog('error', `发送命令失败: ${error.message}`);
    }
}

// 设置融合参数
function setFusionParam() {
    const threshold = document.getElementById('fusionThreshold').value;
    
    if (threshold < 0 || threshold > 1) {
        addLog('error', '参数值必须在 0.0 - 1.0 之间');
        return;
    }
    
    sendCommand('SET_PARAM', `threshold=${threshold}`);
}

// 处理接收到的消息
function handleMessage(data) {
    const now = new Date().toLocaleTimeString('zh-CN');
    document.getElementById('lastResponse').textContent = now;
    
    data = data.trim();
    
    // 解析消息
    if (data === 'HEARTBEAT') {
        document.getElementById('heartbeatStatus').textContent = '正常';
        document.getElementById('heartbeatStatus').style.color = '#2ecc71';
        return;
    }
    
    if (data.startsWith('AUTH|')) {
        handleAuthEvent(data);
    } else if (data.startsWith('DECISION|')) {
        handleDecisionEvent(data);
    } else if (data.startsWith('OK|')) {
        const parts = data.split('|');
        const msg = parts.length > 1 ? parts[1] : '命令执行成功';
        addLog('success', `✓ ${msg}`);
    } else if (data.startsWith('ERROR|')) {
        const parts = data.split('|');
        const msg = parts.length > 1 ? parts[1] : '命令执行失败';
        addLog('error', `✗ ${msg}`);
    } else {
        addLog('info', `收到: ${data}`);
    }
}

// 处理认证事件
function handleAuthEvent(data) {
    // AUTH|FP|123|1|0.95|0.45|NONE
    const parts = data.split('|');
    if (parts.length < 7) return;
    
    const [, authType, userId, result, confidence, fusionScore, decision] = parts;
    
    const typeNames = {
        'FP': '指纹',
        'NFC': 'NFC卡',
        'PIN': 'PIN码'
    };
    
    const typeName = typeNames[authType] || authType;
    const resultText = result === '1' ? '成功' : '失败';
    const resultEmoji = result === '1' ? '✓' : '✗';
    
    const msg = `${resultEmoji} ${typeName}认证 | 用户${userId} | ${resultText} | 置信度${(parseFloat(confidence) * 100).toFixed(0)}% | 融合分数${(parseFloat(fusionScore) * 100).toFixed(0)}%`;
    
    addLog(result === '1' ? 'success' : 'error', msg);
}

// 处理决策事件
function handleDecisionEvent(data) {
    // DECISION|GRANT|0.67
    const parts = data.split('|');
    if (parts.length < 3) return;
    
    const [, decision, score] = parts;
    
    const decisionNames = {
        'GRANT': '✓ 授权通过',
        'DENY': '✗ 拒绝访问',
        'NONE': '⏸ 等待更多认证'
    };
    
    const decisionText = decisionNames[decision] || decision;
    const msg = `决策: ${decisionText} | 融合分数${(parseFloat(score) * 100).toFixed(0)}%`;
    
    addLog(decision === 'GRANT' ? 'success' : 'warning', msg);
}

// 启动心跳
function startHeartbeat() {
    stopHeartbeat();
    heartbeatTimer = setInterval(() => {
        if (isConnected && ws) {
            // 心跳由STM32主动发送，这里只需检查超时
            checkHeartbeatTimeout();
        }
    }, 10000); // 每10秒检查一次
}

// 停止心跳
function stopHeartbeat() {
    if (heartbeatTimer) {
        clearInterval(heartbeatTimer);
        heartbeatTimer = null;
    }
    document.getElementById('heartbeatStatus').textContent = '等待连接...';
    document.getElementById('heartbeatStatus').style.color = '#95a5a6';
}

// 检查心跳超时
function checkHeartbeatTimeout() {
    const lastResponseText = document.getElementById('lastResponse').textContent;
    
    if (lastResponseText === '--') {
        return;
    }
    
    // 如果超过15秒没有收到心跳，显示警告
    const now = new Date();
    const lastResponse = new Date();
    const parts = lastResponseText.split(':');
    if (parts.length === 3) {
        lastResponse.setHours(parseInt(parts[0]), parseInt(parts[1]), parseInt(parts[2]));
        
        const diff = (now - lastResponse) / 1000;
        
        if (diff > 15) {
            document.getElementById('heartbeatStatus').textContent = '超时';
            document.getElementById('heartbeatStatus').style.color = '#e74c3c';
            addLog('warning', '心跳超时，连接可能已断开');
        }
    }
}

// 添加日志
function addLog(type, message) {
    const logPanel = document.getElementById('logPanel');
    const now = new Date();
    const timeStr = now.toLocaleTimeString('zh-CN');
    
    const logItem = document.createElement('div');
    logItem.className = `log-item ${type}`;
    logItem.innerHTML = `
        <span class="log-time">[${timeStr}]</span>
        <span class="log-msg">${message}</span>
    `;
    
    logPanel.appendChild(logItem);
    
    // 限制日志数量（最多100条）
    while (logPanel.children.length > 100) {
        logPanel.removeChild(logPanel.firstChild);
    }
    
    // 自动滚动到底部
    logPanel.scrollTop = logPanel.scrollHeight;
}

// 清空日志
function clearLog() {
    const logPanel = document.getElementById('logPanel');
    logPanel.innerHTML = '<div class="log-item info"><span class="log-time">[系统]</span><span class="log-msg">日志已清空</span></div>';
}

// 页面关闭时断开连接
window.addEventListener('beforeunload', () => {
    if (ws) {
        ws.close();
    }
});

