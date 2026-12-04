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
    expect(html).not.toContain('type="submit"');
  });
  it("offers concrete review only on the trusted host surface", async () => {
    const task = question("policy_approval");
    task.input_requests.q.params._meta = { "io.llama-agent/interaction": {
      title: "Review patch", fingerprint: `sha256:${"a".repeat(64)}`, operation: { path: "file.cpp", before: "<script>old()</script>", after: "new" },
    } };
    const ordinary = await renderToString(createSSRApp(InteractionPanel, { task, busy: false }));
    expect(ordinary).not.toContain("Approve this operation");
    const trusted = await renderToString(createSSRApp(InteractionPanel, { task, busy: false, allowHostReview: true }));
    expect(trusted).toContain("Approve this operation");
    expect(trusted).toContain("file.cpp");
    expect(trusted).toContain("&lt;script&gt;old()&lt;/script&gt;");
    expect(trusted).not.toContain("<script>");
    expect(trusted).not.toContain('type="submit"');
    task.interaction_origin = "native_question";
    const forged = await renderToString(createSSRApp(InteractionPanel, { task, busy: false, allowHostReview: true }));
    expect(forged).not.toContain("Approve this operation");
  });
});
