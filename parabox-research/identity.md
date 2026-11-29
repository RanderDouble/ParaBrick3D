# 样本身份与证据

- 游戏目录：`/home/rander/Project/Lab/CG/Final/Patrick's Parabox`。原始样本只读分析。
- `Patrick's Parabox_Data/Managed/Assembly-CSharp.dll`：SHA-256 `907cbd6a550611549ef2f4de3f97ec1842a9a024b1e96430f1d6b710c20ee9aa`，256000 字节，PE32 CLI、IL-only、AnyCPU，Unity Mono，MVID `1100b4f2-24d9-4548-b385-602613b8f400`。REA 身份证据 `ev_496b3e23cca8baf76fea342c3da042d8a12c26c43c00a82fa7ed6affceb76cfc`，成员清单 `ev_c4f44ae4825f22533c9bf10b750209d9fbe908ab71cfe9e5d7e3082ac3e8a095`。它没有托管入口点；元数据 token 仅对上述哈希及 MVID 有效，既不是文件偏移也不是运行时地址。
- `Patrick's Parabox.exe`：SHA-256 `cc86950665305d1649e999f1b93f580317fe6b8c8c78e4f7b557e9b4acaa8371`，PE32+ x86-64 Windows GUI。objdump 报告静态入口虚拟地址 `0x140001260`（模块首选基址需独立核实；非运行时地址），证据 `ev_2ea7354b2a100ddb2aa224e42a2e1d3d0fb05f52a0a89a62d9eb34e6a11f8d27`；加壳情况尚未核实，游戏逻辑从托管程序集分析。
- 样本清单脚本与 casefile 脚本在技能给出的安装路径未找到；本文件暂代身份台账，REA 证据以导出文件保存。
- 静态 CIL 和反编译得到的是程序代码证据，运行时动作仍需单独验证。未知值不能当成原版常量。
