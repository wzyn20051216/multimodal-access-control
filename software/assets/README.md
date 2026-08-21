# 资源文件夹

## 说明

此文件夹用于存放上位机软件的图标、图片等资源文件。

## 目录结构（规划）

```
assets/
├── icons/          # 图标文件
│   ├── app.ico     # 应用图标
│   ├── lock.png    # 锁定图标
│   ├── unlock.png  # 开锁图标
│   └── ...
│
└── images/         # 图片文件
    ├── logo.png    # Logo
    └── ...
```

## 使用方法

在Python代码中引用：

```python
from PyQt5.QtGui import QIcon, QPixmap

# 设置窗口图标
self.setWindowIcon(QIcon('assets/icons/app.ico'))

# 加载图片
logo = QPixmap('assets/images/logo.png')
```

## TODO

- [ ] 设计应用图标
- [ ] 准备各种状态图标
- [ ] 添加Logo图片

---

**目前可以先不管这个文件夹，专注于功能开发！**

