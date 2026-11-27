# GitHub 上传步骤

只上传当前源码目录。旧交付包、工作区父目录、虚拟环境和其他个人项目不在本次检查范围。

1. 在 GitHub 创建空仓库，建议先选择 Private。不要在 GitHub 自动添加 README，以便首次推送本地源码。
2. 在 GitHub Settings → Emails 开启邮箱隐私，复制 GitHub 实际提供的 noreply 邮箱；不要填写私人邮箱。
3. 解压到新目录后，在该目录执行以下命令。下面尖括号是占位符，需要替换。

```powershell
git init -b main
git config --local user.useConfigOnly true
git config --local user.name '<你的公开昵称>'
git config --local user.email '<GitHub 设置中显示的 noreply 邮箱>'
git config --local core.hooksPath .githooks
python scripts/privacy_check.py
git add .
python scripts/privacy_check.py --staged
git diff --cached --stat
git commit -m "Initial Bottle Lab source"
git remote add origin https://github.com/<账号>/<仓库>.git
git push -u origin main
```

用户名/邮箱仅在本仓库设置，不更改全局设置。本地准备目录已经初始化 main 并配置检查钩子；ZIP 不包含 .git，需要按上面的命令初始化。

使用 GitHub 的登录管理器或 SSH 完成认证，不把访问令牌放进 remote URL、源码或发到聊天中。上述命令用于首次上传；已有仓库应先克隆并审查差异，正常追加提交，避免强制覆盖远程历史。

提交钩子优先使用 .venv 的 Python，其次使用 PATH 中的 python。检查脚本仅显示文件位置和规则名称，不回显匹配值。钩子可被绕过，未知格式密钥也可能漏报，上传前仍须检查暂存文件。

启用 GitHub Push protection 可增加一道拦截。若密钥曾提交到其他地方，应先撤销/轮换；单纯删除文件或添加 .gitignore 不会清除历史。

参考：[GitHub 邮箱说明](https://docs.github.com/en/account-and-profile/reference/email-addresses-reference)、[Push protection](https://docs.github.com/en/code-security/concepts/secret-security/push-protection)、[移除敏感数据](https://docs.github.com/en/authentication/keeping-your-account-and-data-secure/removing-sensitive-data-from-a-repository)。
