# Cadence

Windows 学生日程助手。把课程和考试固定在周历上，自动为作业找空档，留出考前出发时间。

[开发方案](docs/方案.md) · [验收场景](docs/验收.md) · [MITNC-1.1](LICENSE)

## 在 VS Code 中跑测试

安装 C/C++ 扩展，使用支持 C++20 的 64 位 MinGW-w64，确保终端可以找到 `g++.exe`。直接打开本仓库目录，执行「终端 → 运行测试任务」。也可以在仓库根目录的 PowerShell 终端运行以下两行。

```powershell
g++.exe -std=c++20 -Wall -Wextra -Wpedantic -static tests/main.cpp src/planner.cpp src/alarms.cpp -o cadence-tests.exe
.\cadence-tests.exe
```

测试使用虚构日程和指定时间。它们不会修改系统时钟、发出真实的闹铃或连接学校账号。
