"""Steps for the garment (US07, US09) and outfit (US13) management features."""
from behave import given, then, when


@when('the user registers a "{category}" garment named "{name}" with the color "{color}" and the style "{style}"')
@given('the user has registered a "{category}" garment named "{name}" with the color "{color}" and the style "{style}"')
def step_register_garment(context, category, name, color, style):
    context.response = context.request("POST", "/api/v1/garments", {
        "name": name,
        "category": category,
        "colors": [color],
        "styles": [style],
        "description": "Created by the Mirage acceptance tests",
    }, token=context.token)
    if context.response.status == 201:
        context.garment_id = context.response.json["id"]
        context.cleanup.append(("DELETE", "/api/v1/garments/" + context.garment_id))


@when("the user lists the garments of the closet")
def step_list_garments(context):
    context.response = context.request("GET", "/api/v1/garments", token=context.token)


@then("the garment is listed in the closet")
def step_garment_listed(context):
    response = context.request("GET", "/api/v1/garments", token=context.token)
    assert response.status == 200, "Could not list the closet: %s" % response.status
    ids = [item["id"] for item in response.json.get("items", [])]
    assert context.garment_id in ids, "The registered garment is not in the closet"


@when('the user requests the garment "{garment_id}"')
def step_get_garment(context, garment_id):
    context.response = context.request("GET", "/api/v1/garments/" + garment_id, token=context.token)


@when("the user lists the saved outfits")
def step_list_outfits(context):
    context.response = context.request("GET", "/api/v1/outfits", token=context.token)


@when('the user saves an outfit named "{name}" with that garment')
def step_save_outfit(context, name):
    context.response = context.request("POST", "/api/v1/outfits", {
        "garment_ids": [context.garment_id], "name": name,
    }, token=context.token)
    if context.response.status == 201:
        context.cleanup.append(("DELETE", "/api/v1/outfits/" + context.response.json["id"]))


@when('the user saves an outfit named "{name}" without garments')
def step_save_empty_outfit(context, name):
    context.response = context.request("POST", "/api/v1/outfits", {"garment_ids": [], "name": name},
                                       token=context.token)
