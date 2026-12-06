<script setup lang="ts">
import { computed, ref, watch } from "vue";
import { AgentApi, type ProjectSourcesState } from "../api/agent-api";
const props = defineProps<{ projectId: string; apiBase: string; token: string }>();
const api = computed(() => new AgentApi(props.apiBase, props.token));
const state = ref<ProjectSourcesState>();
const error = ref("");
const busy = ref(false);
const name = ref("");
const root = ref("");
const kind = ref<"git" | "directory">("git");
const writable = ref(false);
const database = ref("");
const development = ref("");
const reviewed = ref<Record<string, boolean>>({});
let generation = 0;
async function refresh() {
  const current = ++generation;
  try { const value = await api.value.projectSources(props.projectId); if (current === generation) { state.value = value; error.value = ""; } }
  catch (e) { if (current === generation) error.value = String(e); }
}
watch(() => [props.projectId, props.apiBase, props.token], () => { state.value = undefined; reviewed.value = {}; void refresh(); }, { immediate: true });
async function update(input: Record<string, unknown>) {
  busy.value = true; error.value = "";
  try { await api.value.updateProjectSources(props.projectId, input); reviewed.value = {}; await refresh(); }
  catch (e) { error.value = String(e); }
  finally { busy.value = false; }
}
async function propose() {
  await update({ operation: "propose", source: { name: name.value, root: root.value, kind: kind.value, writable: writable.value,
    profiles: database.value.trim() ? [{ id: "default", compile_commands: database.value.trim() }] : [],
    development_profiles: development.value.split(",").map((item) => item.trim()).filter(Boolean) } });
}
function manage(operation: string, fields: Record<string, unknown>) {
  return update({ operation, ...fields, expected_revision: state.value?.revision, confirmed: true });
}
</script>
<template>
  <details class="project-sources">
    <summary>Project sources</summary>
    <p>Approved sources are shared by this project's sessions. Registering a source grants access to its files.</p>
    <button :disabled="busy" @click="refresh">Refresh sources and index status</button>
    <p v-if="error" role="alert">{{ error }}</p>
    <section v-for="source in state?.sources" :key="source.source_id">
      <strong>{{ source.name }}</strong><p><code>{{ source.root }}</code> — {{ source.writable ? 'read and write' : 'read only' }}</p>
      <p v-if="source.source_id === state?.default_source">Default source</p>
      <button v-else :disabled="busy" @click="manage('set_default', { source_id: source.source_id })">Use as default</button>
      <button :disabled="busy" @click="manage('remove', { source_id: source.source_id })">Revoke source access</button>
      <details><summary>Analysis profiles and status</summary><pre>{{ source.index_status ?? source.profiles }}</pre></details>
    </section>
    <section v-for="proposal in state?.proposals" :key="`${state?.revision}:${proposal.id}`">
      <h4>{{ proposal.replaces_source ? 'Review project execution profiles' : 'Review source proposal' }}: {{ proposal.source.name }}</h4>
      <p><code>{{ proposal.source.root }}</code> — {{ proposal.source.kind }}, {{ proposal.source.writable ? 'read and write' : 'read only' }}</p>
      <pre>{{ proposal.source.profiles }}</pre><p>Development profiles: {{ proposal.source.development_profiles.join(', ') || 'none' }}</p>
      <div v-for="spec in proposal.source.development_specs ?? []" :key="spec.id">
        <p><strong>{{ spec.id }}</strong> · {{ spec.system }} · {{ spec.configuration }}</p>
        <p>Unit <code>{{ spec.unit }}</code> using adapter <code>{{ spec.adapter_profile }}</code></p>
      </div>
      <label><input v-model="reviewed[proposal.id]" type="checkbox" />I approve the displayed source permissions and execution specifications.</label>
      <button :disabled="busy || !reviewed[proposal.id]" @click="manage('approve', { proposal_id: proposal.id })">{{ proposal.replaces_source ? 'Approve profile update' : 'Approve and start indexing' }}</button>
      <button :disabled="busy" @click="manage('reject', { proposal_id: proposal.id })">Reject</button>
    </section>
    <form @submit.prevent="propose">
      <h4>Propose a source</h4>
      <label>Name <input v-model="name" required maxlength="120" /></label>
      <label>Location on the host <input v-model="root" required maxlength="4096" /></label>
      <label>Type <select v-model="kind"><option value="git">Git working tree</option><option value="directory">Directory</option></select></label>
      <label><input v-model="writable" type="checkbox" />Allow file changes</label>
      <label>Compilation database (optional) <input v-model="database" /></label>
      <label>Existing development profiles (comma separated, optional) <input v-model="development" /></label>
      <button :disabled="busy">Submit for review</button>
    </form>
  </details>
</template>
<style scoped>
.project-sources { margin-block: 1rem; }
section, form { border-top: 1px solid #8885; padding-block: .75rem; }
label { display: block; margin-block: .5rem; }
pre, code { white-space: pre-wrap; overflow-wrap: anywhere; }
button { margin: .25rem; }
</style>
