"""Steps shared by every feature of the service."""
import os

from behave import given, then, when


@given("the service is running")
def step_service_running(context):
    response = context.request("GET", "/health")
    assert response.status == 200, f"Health check failed with status {response.status}"


@given("the user is not authenticated")
def step_not_authenticated(context):
    context.token = None


@given("the user is authenticated")
def step_authenticated(context):
    context.token = os.environ["TEST_ACCESS_TOKEN"]


@when("the health endpoint is requested")
def step_request_health(context):
    context.response = context.request("GET", "/health")


@then("the response status is {status:d}")
def step_status(context, status):
    assert context.response.status == status, (
        f"Expected {status}, got {context.response.status}: {context.response.text[:300]}")


@then("the request is rejected as unauthenticated")
def step_unauthenticated(context):
    assert context.response.status == 401, f"Expected 401, got {context.response.status}"


@then("the request is rejected as invalid")
def step_invalid(context):
    assert context.response.status == 400, (
        f"Expected 400, got {context.response.status}: {context.response.text[:300]}")
    assert context.response.json and "error" in context.response.json, "The error body is missing"


@then('the error code is "{code}"')
def step_error_code(context, code):
    assert context.response.json["error"]["code"] == code, context.response.text[:300]


@then('the response contains the field "{field}"')
def step_has_field(context, field):
    assert context.response.json is not None and field in context.response.json, (
        f"Field '{field}' not found in: {context.response.text[:300]}")
