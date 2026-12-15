#include <fstream>
#include <locale>
#include <mutex>
#include <unordered_map>

#include "d3d9_device.h"
#include "d3d9_draw_diagnostics.h"
#include "d3d9_texture.h"
#include "../util/util_env.h"
#include "../util/util_string.h"

namespace dxvk::drawDiagnostics {
  thread_local DrawTrace current;

  namespace {
    struct Capture {
      std::mutex mutex;
      std::unordered_map<const D3D9Rtx*, DrawCounter> devices;
      std::ofstream output;
      std::string path = env::getEnvVar("RTX_DRAW_DIAGNOSTICS_FILE");
      FrameRange range;
      uint32_t nextDevice = 0;
      bool failed = false;

      Capture() {
        if (path.empty()) {
          return;
        }

        auto frames = FrameRange::parse(env::getEnvVar("RTX_DRAW_DIAGNOSTICS_START_FRAME"),
                                        env::getEnvVar("RTX_DRAW_DIAGNOSTICS_FRAME_COUNT"));
        if (!frames) {
          Logger::warn("Draw diagnostics disabled. Invalid start frame or frame count.");
          path.clear();
          return;
        }
        range = *frames;
        output.imbue(std::locale::classic());
      }

      DrawCounter& getCounter(const D3D9Rtx& device) {
        auto [it, inserted] = devices.try_emplace(&device, DrawCounter { nextDevice });
        if (inserted) {
          ++nextDevice;
        }
        return it->second;
      }
    };

    Capture& getCapture() {
      static Capture capture;
      return capture;
    }

    void writeState(std::ostream& output, const Direct3DState9& state) {
      const auto& rs = state.renderStates;
      const auto& viewport = state.viewport;
      const bool transformed = state.vertexDecl != nullptr && state.vertexDecl->TestFlag(D3D9VertexDeclFlag::HasPositionT);
      output << ",\"viewport\":[" << viewport.X << ',' << viewport.Y << ',' << viewport.Width << ',' << viewport.Height
             << "],\"positionT\":" << transformed
             << ",\"vertexShaderBound\":" << (state.vertexShader != nullptr)
             << ",\"pixelShaderBound\":" << (state.pixelShader != nullptr)
             << ",\"zEnable\":" << rs[D3DRS_ZENABLE] << ",\"zWrite\":" << rs[D3DRS_ZWRITEENABLE]
             << ",\"zFunc\":" << rs[D3DRS_ZFUNC] << ",\"cullMode\":" << rs[D3DRS_CULLMODE]
             << ",\"stencilEnable\":" << rs[D3DRS_STENCILENABLE] << ",\"colorWrite\":" << rs[D3DRS_COLORWRITEENABLE]
             << ",\"alphaTest\":" << rs[D3DRS_ALPHATESTENABLE] << ",\"alphaFunc\":" << rs[D3DRS_ALPHAFUNC]
             << ",\"alphaRef\":" << rs[D3DRS_ALPHAREF] << ",\"alphaBlend\":" << rs[D3DRS_ALPHABLENDENABLE]
             << ",\"srcBlend\":" << rs[D3DRS_SRCBLEND] << ",\"dstBlend\":" << rs[D3DRS_DESTBLEND]
             << ",\"blendOp\":" << rs[D3DRS_BLENDOP] << ",\"textureFactor\":" << rs[D3DRS_TEXTUREFACTOR]
             << ",\"renderTarget\":";
      if (state.renderTargets[0] != nullptr) {
        const auto extent = state.renderTargets[0]->GetSurfaceExtent();
        const auto* pTarget = state.renderTargets[0]->GetCommonTexture();
        output << "{\"width\":" << extent.width << ",\"height\":" << extent.height;
        if (pTarget && pTarget->GetImage() != nullptr) {
          output << ",\"descriptorHash\":";
          writeHash(output, pTarget->GetImage()->getDescriptorHash());
        }
        output << '}';
      } else {
        output << "null";
      }

      output << ",\"boundTextures\":[";
      bool first = true;
      for (uint32_t stage = 0; stage < state.textures.size(); ++stage) {
        const auto* pTexture = GetCommonTexture(state.textures[stage]);
        if (!pTexture) {
          continue;
        }
        output << (first ? "" : ",") << "{\"stage\":" << stage;
        first = false;
        if (pTexture->GetImage() != nullptr) {
          output << ",\"hash\":";
          writeHash(output, pTexture->GetImage()->getHash());
          output << ",\"descriptorHash\":";
          writeHash(output, pTexture->GetImage()->getDescriptorHash());
        }
        if (stage < state.textureStages.size()) {
          const auto& tss = state.textureStages[stage];
          output << ",\"texCoordIndex\":" << tss[DXVK_TSS_TEXCOORDINDEX]
                 << ",\"colorOp\":" << tss[DXVK_TSS_COLOROP] << ",\"alphaOp\":" << tss[DXVK_TSS_ALPHAOP];
        }
        output << '}';
      }
      output << "],\"selectedTextures\":[";
      for (uint32_t slot = 0; slot < current.textureCount; ++slot) {
        output << (slot ? "," : "") << "{\"stage\":" << current.textures[slot].stage << ",\"hash\":";
        writeHash(output, current.textures[slot].hash);
        output << '}';
      }
      output << ']';
    }
  }

  void begin(const D3D9Rtx& device, const Direct3DState9& state, const char* pApi,
             D3DPRIMITIVETYPE primitiveType, uint32_t primitiveCount) {
    current = {};
    current.pApi = pApi;

    // These calls exit before reaching the Remix preparation hooks.
    if (state.vertexDecl == nullptr || !primitiveCount) {
      current.pDisposition = "rejected";
      current.pReason = state.vertexDecl == nullptr ? "missing_vertex_declaration" : "zero_primitives";
      record(device, state, { primitiveType, 0, 0, 0, 0, primitiveCount, FALSE }, 0, 0, 0);
    }
  }

  void record(const D3D9Rtx& device, const Direct3DState9& state, const D3D9Rtx::DrawContext& draw,
              PrepareDrawFlags flags, uint32_t instanceCount, uint32_t stride) {
    auto& capture = getCapture();
    if (capture.path.empty()) {
      return;
    }

    std::lock_guard lock(capture.mutex);
    auto& id = capture.getCounter(device);
    if (!capture.range.contains(id.frame) || capture.failed) {
      return;
    }

    auto& output = capture.output;
    if (!output.is_open()) {
      output.open(str::tows(capture.path.c_str()).c_str(), std::ios::out | std::ios::trunc);
    }

    current.write(output, id, current.pApi, flags, (flags & PrepareDrawFlag::CommitToRayTracing) != 0,
                  (flags & PrepareDrawFlag::OriginalDrawCall) != 0);
    ++id.draw;
    output << ",\"primitiveType\":" << uint32_t(draw.PrimitiveType) << ",\"primitiveCount\":" << draw.PrimitiveCount;
    if (instanceCount) {
      output << ",\"instanceCount\":" << instanceCount << ",\"stride\":" << stride
             << ",\"baseVertexIndex\":" << draw.BaseVertexIndex << ",\"minVertexIndex\":" << draw.MinVertexIndex
             << ",\"numVertices\":" << draw.NumVertices << ",\"startIndex\":" << draw.StartIndex
             << ",\"indexCount\":" << (draw.Indexed ? GetVertexCount(draw.PrimitiveType, draw.PrimitiveCount) : 0)
             << ",\"vertexCount\":" << current.vertexCount;
    }
    writeState(output, state);
    output << "}\n";
    if (!output) {
      Logger::warn("Draw diagnostics disabled. Cannot open or write RTX_DRAW_DIAGNOSTICS_FILE.");
      capture.failed = true;
    }
  }

  void endFrame(const D3D9Rtx& device) {
    auto& capture = getCapture();
    if (!capture.path.empty()) {
      std::lock_guard lock(capture.mutex);
      auto& id = capture.getCounter(device);
      if (capture.range.contains(id.frame) && capture.output.is_open()) {
        capture.output.flush();
      }
      id.endFrame();
    }
  }

  void release(const D3D9Rtx& device) {
    auto& capture = getCapture();
    std::lock_guard lock(capture.mutex);
    capture.devices.erase(&device);
  }
}
