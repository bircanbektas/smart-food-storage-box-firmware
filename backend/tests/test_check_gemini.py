import check_gemini
from advice import AiUnavailable


def test_the_measurement_finds_good_and_bad_tips():
    prompts = []

    def ai(_instructions, prompt):
        prompts.append(prompt)
        if len(prompts) == 1:
            return "Everything in the box is fine. Keep the lid closed."
        if len(prompts) == 2:
            return "The milk is spoiled. Throw it away."
        if len(prompts) == 3:
            raise AiUnavailable("HTTP 429")
        return "The banana is too warm. Move it to a colder shelf."

    results = check_gemini.run(ai, check_gemini.SITUATIONS[:4], pause=lambda _seconds: None)
    assert len(prompts) == 4                    # every situation is new for the backend
    assert results[0]["problems"] == []
    assert "not accepted by the backend" in results[1]["problems"]
    assert "no answer from the AI" in results[2]["problems"]
    assert results[3]["problems"] == ["misleading: too warm"]
    assert "**1 of 4**" in check_gemini.report(results, "test")
