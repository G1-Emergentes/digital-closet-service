@US07 @US09
Feature: Garment management in the digital closet
  As a Mirage user
  I want to register and consult the garments of my closet
  So that I always know what clothes I have available

  Background:
    Given the service is running

  Scenario: Health check of the Digital Closet service
    When the health endpoint is requested
    Then the response status is 200

  Scenario: The closet cannot be listed without authentication
    Given the user is not authenticated
    When the user lists the garments of the closet
    Then the request is rejected as unauthenticated

  @authenticated
  Scenario: An authenticated user registers a garment
    Given the user is authenticated
    When the user registers a "TOP" garment named "White shirt" with the color "WHITE" and the style "CASUAL"
    Then the response status is 201
    And the response contains the field "id"
    And the garment is listed in the closet

  @authenticated
  Scenario: A garment with an unknown category is rejected
    Given the user is authenticated
    When the user registers a "SPACESUIT" garment named "Unknown" with the color "WHITE" and the style "CASUAL"
    Then the request is rejected as invalid

  @authenticated
  Scenario: A garment that does not exist is not found
    Given the user is authenticated
    When the user requests the garment "00000000-0000-4000-8000-000000000000"
    Then the response status is 404
