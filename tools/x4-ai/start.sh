#!/bin/sh
# Start the LiteLLM proxy on all interfaces so the X4 can reach it over Wi-Fi.
cd "$(dirname "$0")" && exec .venv/bin/litellm --config config.yaml --host 0.0.0.0 --port 4000
