# REST 服务契约

- [OpenAPI](openapi.yaml) 提供路由、身份范围和响应格式。
- [JSON Schema](schemas/) 用于服务端请求验证。
- [语义规范](SPEC.md) 记录存储、图像编码和刷新行为。
- [示例日计划](examples/day_plan_2026-12-14.json) 使用合成数据。

在项目根目录运行 `python tests/run_contract.py`。脚本创建临时 SQLite 和测试凭据，执行 27 项 HTTP 检查。直接调用 `contract_tests.py` 时请使用专用验收实例，因为测试会写入日计划、画面和 ACK。
