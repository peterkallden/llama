import { describe, expect, it } from "vitest";
import { createSSRApp } from "vue";
import { renderToString } from "vue/server-renderer";
import InteractionPanel from "./InteractionPanel.vue";
import type { HostAssignment } from "../api/agent-api";

function question(origin: HostAssignment["interaction_origin"]): HostAssignment {
  return { task_id: "task", session_id: "session", turn_id: "turn", status: "input_required",
    interaction_revision: 1, interaction_origin: origin, input_requests: { q: { method: "elicitation/create", params: {
      message: "<script>untrusted()</script>", requestedSchema: { type: "object", properties: { language: { type: "string", enum: ["Rust", "C++"] } } },
      _meta: { "io.llama-agent/interaction": { title: "Choose language", kind: "approval", recommended: { language: "Rust" } } },
    } } } };
}
describe("native interaction presentation", () => {
  it("escapes tool text and renders a recommendation without submitting it", async () => {
    let replies = 0;
    const html = await renderToString(createSSRApp(InteractionPanel, { task: question("native_question"), busy: false, onRespond: () => { replies++; } }));
    expect(html).toContain("&lt;script&gt;untrusted()&lt;/script&gt;");
    expect(html).toContain("Choose language");
    expect(html).toContain("Rust");
    expect(html).not.toContain("<script>");
    expect(html).not.toContain(">Approve<");
    expect(replies).toBe(0);
  });
  it("does not turn a policy request into an ordinary permission button", async () => {
    const html = await renderToString(createSSRApp(InteractionPanel, { task: question("policy_approval"), busy: false }));
    expect(html).toContain("This form cannot grant permission");
    expect(html).toMatch(/type="submit"[^>]*disabled/);
  });
});
