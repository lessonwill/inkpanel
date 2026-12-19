FROM node:22-bookworm-slim
RUN npm install -g @openai/codex@0.177.4 && codex --version && npm cache clean --force
ENV CODEX_HOME=/home/node/.codex
RUN mkdir -p /home/node/.codex && chown node:node /home/node/.codex
WORKDIR /srv
COPY server.mjs agenda.mjs ical.mjs ICAL-LICENSE.txt test-agenda.mjs ./
USER node
CMD ["node","server.mjs"]

