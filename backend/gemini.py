"""The only module that knows the AI provider. Replace it to switch provider."""
from base64 import b64encode
import logging
import os

import httpx


GEMINI_URL = "https://generativelanguage.googleapis.com/v1beta/interactions"
DEFAULT_MODEL = "gemini-3.5-flash-lite"
# httpx limits each phase separately. Together these stay close to the agreed 10 s.
TIMEOUT = httpx.Timeout(8, connect=2)
PHOTO_TIMEOUT = httpx.Timeout(25, connect=2)
logger = logging.getLogger(__name__)


class AiUnavailable(Exception):
    """The provider gave no usable answer. Messages never contain the API key."""


class GeminiClient:
    def __init__(self, api_key: str, model: str = DEFAULT_MODEL, transport=None):
        self.model = model
        # The key travels in a header, so it cannot end up in logged URLs.
        self._http = httpx.Client(
            headers={"x-goog-api-key": api_key}, timeout=TIMEOUT, transport=transport,
        )

    def __call__(self, instructions: str, prompt: str, images: tuple[bytes, ...] = ()) -> str:
        """`images` are JPEG files."""
        content = prompt if not images else [
            {"type": "text", "text": prompt},
            *({"type": "image", "mime_type": "image/jpeg", "data": b64encode(image).decode()} for image in images),
        ]
        try:
            response = self._http.post(GEMINI_URL, timeout=PHOTO_TIMEOUT if images else TIMEOUT, json={
                "model": self.model,
                "system_instruction": instructions,
                "input": content,
                # Google keeps interactions by default. We do not need that.
                "store": False,
                # The token limit includes the model's thinking tokens.
                "generation_config": {"max_output_tokens": 512, "thinking_level": "minimal"},
            })
        except httpx.HTTPError as error:
            raise AiUnavailable(type(error).__name__) from None
        if not response.is_success:
            raise AiUnavailable(f"HTTP {response.status_code}")
        try:
            body = response.json()
            if body["status"] != "completed":
                raise AiUnavailable(f"status {body['status']}")
            return "".join(
                part["text"]
                for step in body["steps"] if step["type"] == "model_output"
                for part in step["content"] if part["type"] == "text"
            )
        except (ValueError, KeyError, TypeError):
            raise AiUnavailable("unexpected response format") from None


def gemini_from_environment() -> GeminiClient | None:
    api_key = os.getenv("GEMINI_API_KEY")
    if not api_key:
        logger.warning("GEMINI_API_KEY is not set. Storage advice uses the rule-based tips.")
        return None
    return GeminiClient(api_key, os.getenv("GEMINI_MODEL") or DEFAULT_MODEL)
