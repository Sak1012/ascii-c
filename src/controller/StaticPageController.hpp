#pragma once

#include <oatpp/core/macro/component.hpp>
#include <oatpp/core/macro/codegen.hpp>
#include <oatpp/web/server/api/ApiController.hpp>

#include OATPP_CODEGEN_BEGIN(ApiController)

class StaticPageController : public oatpp::web::server::api::ApiController {
public:
  explicit StaticPageController(const std::shared_ptr<oatpp::data::mapping::ObjectMapper>& objectMapper)
      : oatpp::web::server::api::ApiController(objectMapper) {}

  static std::shared_ptr<StaticPageController> createShared() {
    OATPP_COMPONENT(std::shared_ptr<oatpp::data::mapping::ObjectMapper>, objectMapper);
    return std::make_shared<StaticPageController>(objectMapper);
  }

  ENDPOINT("GET", "/", root) {
    constexpr auto html = R"ASCII(<!DOCTYPE html>
<html lang="en">
  <head>
    <meta charset="UTF-8">
    <title>ASCII Converter</title>
    <style>
      :root {
        color-scheme: light;
        font-family: ui-monospace, SFMono-Regular, SFMono, Menlo, Monaco, Consolas, "Courier New", "Liberation Mono", monospace;
        --frame-aspect: 16/9;
      }
      * { box-sizing: border-box; }
      body {
        margin: 0;
        padding: 2rem clamp(1rem, 5vw, 3rem);
        color: #222;
        background: #f5f5f5;
      }
      h1 { display: none; }
      p { display: none; }
      .toolbar {
        max-width: 1024px;
        margin: 0 auto 1rem;
        display: grid;
        grid-template-columns: auto minmax(180px, 280px) auto auto auto 1fr;
        align-items: center;
        gap: 0.75rem;
        font-size: 0.85rem;
        color: #333;
      }
      .toolbar label {
        display: none;
      }
      .toolbar input[type="text"] {
        width: 240px;
        padding: 0.4rem 0.6rem;
        border: 1px solid #cfcfcf;
        border-radius: 4px;
        font-size: 0.85rem;
        background: #fff;
      }
      .toolbar input[type="file"] {
        font-size: 0.85rem;
      }
      .toolbar button {
        padding: 0.45rem 0.9rem;
        border-radius: 4px;
        border: none;
        font-size: 0.85rem;
        font-weight: 600;
        color: #fff;
        background: #2f7ffd;
        cursor: pointer;
      }
      .toolbar button:disabled { opacity: 0.6; cursor: not-allowed; }
      .panel {
        max-width: 1024px;
        margin: 0 auto 1.5rem;
        background: #fff;
        border: 1px solid #dcdcdc;
        border-radius: 10px;
        padding: clamp(1rem, 2vw, 1.75rem);
        box-shadow: 0 8px 18px rgba(0, 0, 0, 0.06);
      }
      .status-text {
        margin-left: auto;
        color: #555;
        font-size: 0.85rem;
      }
      .hidden { display: none !important; }
      .frame-title { font-weight: 600; margin-bottom: 0.5rem; }
      .frame-body {
        width: 100%;
        background: #fafafa;
        border: 1px solid #ddd;
        border-radius: 10px;
        display: flex;
        align-items: center;
        justify-content: center;
        padding: 0.75rem;
        overflow: hidden;
      }
      .frame-body.preview {
        aspect-ratio: var(--frame-aspect);
      }
      .frame-body.ascii {
        aspect-ratio: auto;
        min-height: 0;
        overflow: visible;
        padding: 0;
      }
      #preview-image, #preview-video {
        width: 100%;
        height: 100%;
        object-fit: contain;
        background: #fff;
      }
      #preview-placeholder {
        text-align: center;
        color: #777;
        padding: 1rem;
      }
      #ascii-panel {
        background: transparent;
        border: none;
        box-shadow: none;
        padding: 0;
      }
      #ascii-panel .frame-body {
        background: transparent;
        border: none;
        border-radius: 0;
        box-shadow: none;
      }
      #ascii-panel .frame-title {
        margin: 0 0 0.5rem;
      }
      #ascii-frame {
        background: transparent;
        width: 100%;
        overflow: visible;
        min-height: 0;
      }
      #ascii-output {
        margin: 0;
        white-space: pre;
        color: #000;
        font-family: inherit;
        user-select: text;
        text-align: left;
        display: block;
        width: 100%;
      }
      @media (max-width: 768px) {
        body { padding: 1.5rem; }
        .panel { padding: 1.25rem; }
      }
    </style>
  </head>
  <body>
    <div class="toolbar">
      <strong>ascii-c</strong>
      <input id="palette-input" type="text" placeholder="Palette (≥5 chars)" minlength="5">
      <input id="media-input" type="file" accept="image/*,video/*">
      <button id="convert-btn" type="button">Convert</button>
      <span></span>
      <span id="status" class="status-text"></span>
    </div>

    <div class="panel hidden" id="preview-panel">
      <div class="frame-title">Preview</div>
      <div class="frame-body preview" id="preview-frame">
        <div id="preview-placeholder">Select a file to preview.</div>
        <img id="preview-image" class="hidden" alt="Preview">
        <video id="preview-video" class="hidden" muted loop playsinline></video>
      </div>
    </div>

    <div class="panel hidden" id="ascii-panel">
      <div class="frame-body ascii" id="ascii-frame">
        <pre id="ascii-output"></pre>
      </div>
    </div>

    <script>
      const paletteInput = document.getElementById('palette-input');
      const mediaInput = document.getElementById('media-input');
      const convertBtn = document.getElementById('convert-btn');
      const statusEl = document.getElementById('status');
      const previewPanel = document.getElementById('preview-panel');
      const previewFrame = document.getElementById('preview-frame');
      const asciiPanel = document.getElementById('ascii-panel');
      const asciiFrame = document.getElementById('ascii-frame');
      const asciiOutput = document.getElementById('ascii-output');
      const previewImage = document.getElementById('preview-image');
      const previewVideo = document.getElementById('preview-video');
      const previewPlaceholder = document.getElementById('preview-placeholder');

      const DEFAULT_FRAME_DELAY = 100;
      let previewUrl = null;
      let playbackTimeout = null;
      let frames = [];
      let frameDurations = [];
      let frameIndex = 0;
      let previewDimensions = { width: null, height: null };
      let asciiColumns = 0;
      let asciiRows = 0;

      function setStatus(message = '') {
        statusEl.textContent = message;
      }

      function resetAscii() {
        if (playbackTimeout) {
          clearTimeout(playbackTimeout);
          playbackTimeout = null;
        }
        frames = [];
        frameDurations = [];
        frameIndex = 0;
        asciiColumns = 0;
        asciiRows = 0;
        asciiOutput.textContent = '';
        asciiOutput.style.fontSize = '';
        asciiOutput.style.lineHeight = '';
        asciiPanel.classList.add('hidden');
      }

      function clearPreview() {
        if (previewUrl) {
          URL.revokeObjectURL(previewUrl);
          previewUrl = null;
        }
        previewPanel.classList.add('hidden');
        previewPlaceholder.textContent = 'Select a file to preview.';
        previewPlaceholder.classList.remove('hidden');
        previewImage.classList.add('hidden');
        previewVideo.pause();
        previewVideo.removeAttribute('src');
        previewVideo.load();
        previewVideo.classList.add('hidden');
        previewDimensions = { width: null, height: null };
      }

      function applyAspectRatio(width, height) {
        if (!width || !height) return;
        const ratio = width / height;
        if (ratio > 0 && Number.isFinite(ratio)) {
          document.documentElement.style.setProperty('--frame-aspect', ratio);
        }
        requestAnimationFrame(() => {
          const rect = previewFrame.getBoundingClientRect();
          previewDimensions = {
            width: rect.width,
            height: rect.height
          };
        });
      }

      function handleMediaChange() {
        resetAscii();
        if (previewUrl) {
          URL.revokeObjectURL(previewUrl);
          previewUrl = null;
        }

        const file = mediaInput.files[0];
        if (!file) {
          clearPreview();
          return;
        }

        previewPanel.classList.remove('hidden');
        previewPlaceholder.classList.add('hidden');
        asciiPanel.classList.add('hidden');

        previewUrl = URL.createObjectURL(file);
        if (file.type.startsWith('image/')) {
          previewImage.src = previewUrl;
          previewImage.onload = () => applyAspectRatio(previewImage.naturalWidth, previewImage.naturalHeight);
          previewImage.classList.remove('hidden');
          previewVideo.classList.add('hidden');
        } else if (file.type.startsWith('video/')) {
          previewVideo.src = previewUrl;
          previewVideo.onloadedmetadata = () => {
            applyAspectRatio(previewVideo.videoWidth, previewVideo.videoHeight);
            previewVideo.play().catch(() => {});
          };
          previewVideo.classList.remove('hidden');
          previewImage.classList.add('hidden');
        } else {
          previewPlaceholder.textContent = 'Unsupported file format. Please choose an image or video.';
          previewPlaceholder.classList.remove('hidden');
          previewImage.classList.add('hidden');
          previewVideo.classList.add('hidden');
        }
      }

      mediaInput.addEventListener('change', handleMediaChange);

      function fitAsciiToFrame(frameText = asciiOutput.textContent) {
        if (!frameText || asciiPanel.classList.contains('hidden')) {
          return;
        }
        const lines = frameText.split('\\n');
        const hasTrailingEmpty = lines.length > 0 && lines[lines.length - 1] === '';
        const trimmed = hasTrailingEmpty ? lines.slice(0, -1) : lines;
        const rows = asciiRows || Math.max(trimmed.length, 1);
        const cols = asciiColumns || trimmed.reduce((max, line) => Math.max(max, line.length), 1) || 1;

        const availableWidth = previewDimensions.width || asciiFrame.clientWidth || asciiFrame.offsetWidth || 1;
        const availableHeight = previewDimensions.height || asciiFrame.clientHeight || asciiFrame.offsetHeight || 1;
        const charWidthRatio = 0.55;
        const widthBased = availableWidth / (cols * charWidthRatio);
        const heightBased = availableHeight / (rows * 1.0);
        const fontSize = Math.max(6, Math.min(72, Math.min(widthBased, heightBased)));

        asciiOutput.style.fontSize = `${fontSize}px`;
        asciiOutput.style.lineHeight = `${fontSize * 1.15}px`;

        const finalWidth = previewDimensions.width || cols * fontSize * charWidthRatio;
        const finalHeight = previewDimensions.height || rows * fontSize * 1.0;
        asciiFrame.style.width = `${finalWidth}px`;
        asciiFrame.style.height = `${finalHeight}px`;
      }

      function setAsciiFrame(frameText) {
        asciiOutput.textContent = frameText;
        requestAnimationFrame(() => fitAsciiToFrame(frameText));
      }

      function queueNextFrame() {
        if (frames.length <= 1) {
          return;
        }
        const durationMs = frameDurations[frameIndex] > 0 ? frameDurations[frameIndex] : DEFAULT_FRAME_DELAY;
        playbackTimeout = setTimeout(() => {
          frameIndex = (frameIndex + 1) % frames.length;
          setAsciiFrame(frames[frameIndex]);
          queueNextFrame();
        }, durationMs);
      }

      async function handleConvert() {
        resetAscii();
        const palette = paletteInput.value.trim();
        const file = mediaInput.files[0];

        if (!palette || palette.length < 5) {
          alert('Palette must contain at least 5 characters.');
          return;
        }
        if (!file) {
          alert('Please choose a photo or video to convert.');
          return;
        }

        convertBtn.disabled = true;
        setStatus('Converting');

        const form = new FormData();
        form.append('palette', palette);
        form.append('media', file, file.name);

        try {
          const response = await fetch('/api/ascii', { method: 'POST', body: form });
          if (!response.ok) {
            const errorText = await response.text();
            throw new Error(errorText || 'Conversion failed.');
          }

          const payload = await response.json();
          const mediaType = payload.mediaType || 'text/plain';
          const framesFromPayload = Array.isArray(payload.frames)
            ? payload.frames.filter(frame => typeof frame === 'string' && frame.length > 0)
            : [];
          const asciiArt = typeof payload.asciiArt === 'string' ? payload.asciiArt : '';
          const durationsPayload = Array.isArray(payload.frameDurationsMs)
            ? payload.frameDurationsMs.map(Number)
            : [];
          asciiColumns = Number(payload.frameWidth) || 0;
          asciiRows = Number(payload.frameHeight) || 0;

          frames = framesFromPayload.length ? framesFromPayload : (asciiArt ? [asciiArt] : []);
          if (!frames.length) {
            throw new Error('Received empty ASCII content.');
          }

          frameDurations = frames.map((_, idx) => {
            const value = durationsPayload[idx];
            return Number.isFinite(value) && value > 0 ? value : DEFAULT_FRAME_DELAY;
          });

          const isVideoResponse = mediaType.includes('ascii-video') || frames.length > 1;

          previewPanel.classList.add('hidden');
          asciiPanel.classList.remove('hidden');

          frameIndex = 0;
          setAsciiFrame(frames[0]);

          if (isVideoResponse && frames.length > 1) {
            while (frameDurations.length < frames.length) {
              frameDurations.push(frameDurations.length ? frameDurations[frameDurations.length - 1] : DEFAULT_FRAME_DELAY);
            }
            queueNextFrame();
            setStatus('Playing');
          } else {
            frameDurations = [];
            setStatus('Generated');
          }
        } catch (error) {
          setStatus('');
          alert(error.message || 'Conversion failed.');
          if (mediaInput.files.length) {
            previewPanel.classList.remove('hidden');
          }
        } finally {
          convertBtn.disabled = false;
        }
      }

      convertBtn.addEventListener('click', handleConvert);

      window.addEventListener('resize', () => {
        if (!asciiPanel.classList.contains('hidden') && frames.length) {
          fitAsciiToFrame(frames[frameIndex] || frames[0]);
        }
      });
    </script>
  </body>
</html>
)ASCII";
    auto response = createResponse(Status::CODE_200, html);
    response->putHeader(oatpp::web::protocol::http::Header::CONTENT_TYPE, "text/html; charset=utf-8");
    return response;
  }
};

#include OATPP_CODEGEN_END(ApiController)
