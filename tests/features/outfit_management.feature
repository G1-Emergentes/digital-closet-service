@US13
Feature: Outfit management
  As a Mirage user
  I want to save combinations of my garments as outfits
  So that I can plan what to wear and reuse my favorite looks

  Background:
    Given the service is running

  Scenario: Outfits cannot be listed without authentication
    Given the user is not authenticated
    When the user lists the saved outfits
    Then the request is rejected as unauthenticated

  @authenticated
  Scenario: An authenticated user saves an outfit with a registered garment
    Given the user is authenticated
    And the user has registered a "BOTTOM" garment named "Blue jeans" with the color "BLUE" and the style "CASUAL"
    When the user saves an outfit named "Weekend" with that garment
    Then the response status is 201
    And the response contains the field "id"

  @authenticated
  Scenario: An outfit without garments is rejected
    Given the user is authenticated
    When the user saves an outfit named "Empty" without garments
    Then the request is rejected as invalid
