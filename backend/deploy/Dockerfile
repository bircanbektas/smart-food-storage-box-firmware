FROM python:3.13-slim
ENV PYTHONDONTWRITEBYTECODE=1 PYTHONUNBUFFERED=1
WORKDIR /srv/p11
COPY requirements.txt .
RUN pip install --no-cache-dir -r requirements.txt \
    && useradd --system --uid 10001 p11 \
    && install -d -o p11 -g p11 /data
COPY *.py ./
COPY webapp ./webapp
COPY dashboard ./dashboard
COPY deploy/emqx-ca.crt ./emqx-ca.crt
USER p11
HEALTHCHECK --interval=30s --timeout=5s --start-period=20s \
    CMD ["python", "-c", "import urllib.request; urllib.request.urlopen('http://127.0.0.1:8000/health', timeout=4)"]
# One process only: the advice cache and the MQTT session belong to a single backend.
CMD ["python", "-m", "uvicorn", "main:app", "--host", "0.0.0.0", "--port", "8000"]
