"""Behave environment for the Mirage acceptance tests (BDD).

The scenarios run against a running instance of the service.

Environment variables:
  TEST_API_BASE_URL     Base URL of the service (default: http://127.0.0.1:8081).
  TEST_ACCESS_TOKEN     IAM access token of a test user. Required by @authenticated scenarios.
  TEST_USER_EMAIL       E-mail of an existing test user. Required by @live_credentials scenarios.
  TEST_USER_PASSWORD    Password of that test user. Required by @live_credentials scenarios.

Scenarios whose variables are not configured are skipped instead of failing.
"""
import json
import os
import urllib.error
import urllib.request

DEFAULT_BASE_URL = "http://127.0.0.1:8081"


class ApiResponse:
    def __init__(self, status, headers, body):
        self.status = status
        self.headers = headers
        self.text = body.decode("utf-8", errors="replace") if body else ""
        try:
            self.json = json.loads(self.text) if self.text else None
        except ValueError:
            self.json = None


def _request(context, method, path, body=None, token=None):
    headers = {"Accept": "application/json"}
    data = None
    if body is not None:
        headers["Content-Type"] = "application/json"
        data = json.dumps(body).encode("utf-8")
    if token:
        headers["Authorization"] = "Bearer " + token
    request = urllib.request.Request(context.base_url + path, data=data, headers=headers, method=method)
    try:
        with urllib.request.urlopen(request, timeout=60) as response:
            return ApiResponse(response.status, response.headers, response.read())
    except urllib.error.HTTPError as error:
        with error:
            return ApiResponse(error.code, error.headers, error.read())


def before_all(context):
    context.base_url = os.environ.get("TEST_API_BASE_URL", DEFAULT_BASE_URL).rstrip("/")
    context.request = lambda method, path, body=None, token=None: _request(context, method, path, body, token)


def before_scenario(context, scenario):
    context.token = None
    context.response = None
    context.cleanup = []
    if "authenticated" in scenario.effective_tags and not os.environ.get("TEST_ACCESS_TOKEN"):
        scenario.skip("TEST_ACCESS_TOKEN is not configured")
    if "live_credentials" in scenario.effective_tags and not (
            os.environ.get("TEST_USER_EMAIL") and os.environ.get("TEST_USER_PASSWORD")):
        scenario.skip("TEST_USER_EMAIL / TEST_USER_PASSWORD are not configured")


def after_scenario(context, scenario):
    for method, path in reversed(getattr(context, "cleanup", [])):
        context.request(method, path, token=context.token)
