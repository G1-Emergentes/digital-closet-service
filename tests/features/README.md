# Acceptance tests (BDD)

Gherkin scenarios (`*.feature`) and their step definitions (`steps/`), executed with
[behave](https://behave.readthedocs.io/) against a running instance of the service.

```powershell
pip install behave
# Start the service first (default http://127.0.0.1:8081)
$env:TEST_API_BASE_URL = "http://127.0.0.1:8081"
$env:TEST_ACCESS_TOKEN = "<IAM access token of a test user>"   # @authenticated scenarios
behave tests/features
```

Scenarios tagged `@authenticated` or `@live_credentials` are skipped when their variables are not set.
Tags `@USxx` / `@TSxx` link each feature with the User Stories of the Product Backlog.
