<script setup lang="ts">
import { computed, reactive, watch } from "vue";
import PreparedOperationView from "./PreparedOperationView.vue";
import type { HostAssignment } from "../api/agent-api";
type Property = { type: string; title?: string; description?: string; enum?: string[]; minimum?: number; maximum?: number;
  minLength?: number; maxLength?: number; items?: { type?: string; enum?: string[] } };
type Schema = { type?: string; properties?: Record<string, Property>; required?: string[] };
const props = defineProps<{ task: HostAssignment; busy: boolean; allowHostReview?: boolean }>();
const emit = defineEmits<{ respond: [responses: Record<string, unknown>]; cancel: []; review: [value: { fingerprint: string; approved: boolean }] }>();
const answers = reactive<Record<string, Record<string, string | number | boolean | string[]>>>({});
const forms = computed(() => Object.entries(props.task.input_requests).map(([id, request]) => {
  const params = request.params;
  const metadata = params._meta as Record<string, unknown> | undefined;
  const presentation = metadata?.["io.llama-agent/interaction"] as Record<string, unknown> | undefined;
  const schema = params.requestedSchema as Schema | undefined;
  const properties = schema?.properties ?? {};
  const supported = request.method === "elicitation/create" && schema?.type === "object" &&
    Object.values(properties).every((field) => ["string", "boolean", "integer", "number"].includes(field.type) ||
      (field.type === "array" && field.items?.type === "string" && Array.isArray(field.items.enum)));
  return { id, schema, properties, supported, message: typeof params.message === "string" ? params.message : "Input required",
    title: typeof presentation?.title === "string" ? presentation.title : "Question",
    reason: typeof presentation?.reason === "string" ? presentation.reason : "",
    fingerprint: typeof presentation?.fingerprint === "string" ? presentation.fingerprint : "",
    operation: presentation?.operation,
    recommended: presentation?.recommended as Record<string, unknown> | undefined };
}));
const canReview = computed(() => props.allowHostReview && props.task.interaction_origin === "policy_approval" &&
  forms.value.length === 1 && forms.value[0].operation && typeof forms.value[0].operation === "object" &&
  !Array.isArray(forms.value[0].operation) && Object.keys(forms.value[0].operation).length > 0 && /^sha256:[a-f0-9]{64}$/.test(forms.value[0].fingerprint));
function review(approved: boolean) {
  if (canReview.value && !props.busy) emit("review", { fingerprint: forms.value[0].fingerprint, approved });
}
const canRespond = computed(() => props.task.interaction_origin !== "policy_approval" && forms.value.length > 0 && forms.value.every((form) => form.supported));
watch(() => `${props.task.task_id}:${props.task.interaction_revision}`, () => {
  for (const key of Object.keys(answers)) delete answers[key];
  for (const form of forms.value) {
    answers[form.id] = {};
    for (const [name, field] of Object.entries(form.properties)) {
      const value = form.recommended?.[name];
      answers[form.id][name] = typeof value === "string" || typeof value === "number" || typeof value === "boolean"
        ? value : Array.isArray(value) && value.every((item) => typeof item === "string") ? [...value]
          : field.type === "array" ? [] : field.type === "boolean" ? false : "";
    }
  }
}, { immediate: true });
function respond(action: "accept" | "decline") {
  if (!canRespond.value || props.busy) return;
  const responses: Record<string, unknown> = {};
  for (const form of forms.value) {
    const content = Object.fromEntries(Object.entries(answers[form.id]).filter(([name, value]) => value !== "" || form.schema?.required?.includes(name)));
    responses[form.id] = action === "accept" ? { action, content } : { action };
  }
  emit("respond", responses);
}
</script>

<template>
  <section class="interaction-panel" aria-label="Pending question" aria-live="polite">
    <p class="muted">{{ task.interaction_origin === 'external' ? 'Question from an external tool' : 'Question for this assignment' }}</p>
    <form @submit.prevent="respond('accept')">
      <fieldset v-for="form in forms" :key="form.id" :disabled="busy || !canRespond">
        <legend>{{ form.title }}</legend>
        <p>{{ form.message }}</p><p v-if="form.reason" class="muted">{{ form.reason }}</p>
        <p v-if="!form.supported">This input format is unavailable here. Use a supported client or cancel the assignment.</p>
        <label v-for="(field, name) in (task.interaction_origin === 'policy_approval' ? {} : form.properties)" :key="name" class="interaction-field">
          <span>{{ field.title || name }}{{ form.schema?.required?.includes(name) ? ' *' : '' }}</span>
          <select v-if="field.enum" v-model="answers[form.id][name]" :required="form.schema?.required?.includes(name)">
            <option value="" disabled>Choose an option</option><option v-for="value in field.enum" :key="value" :value="value">{{ value }}</option>
          </select>
          <select v-else-if="field.type === 'array'" v-model="answers[form.id][name]" multiple>
            <option v-for="value in field.items?.enum" :key="value" :value="value">{{ value }}</option>
          </select>
          <input v-else-if="field.type === 'boolean'" v-model="answers[form.id][name]" type="checkbox" />
          <input v-else-if="field.type === 'number' || field.type === 'integer'" v-model.number="answers[form.id][name]" type="number"
            :step="field.type === 'integer' ? 1 : 'any'" :min="field.minimum" :max="field.maximum" :required="form.schema?.required?.includes(name)" />
          <textarea v-else :value="String(answers[form.id][name])" @input="answers[form.id][name] = ($event.target as HTMLTextAreaElement).value" rows="2" :minlength="field.minLength" :maxlength="field.maxLength" :required="form.schema?.required?.includes(name)" />
          <small v-if="field.description">{{ field.description }}</small>
        </label>
      </fieldset>
      <template v-if="task.interaction_origin === 'policy_approval'">
        <p v-if="!canReview">Operation approval requires the host review surface. This form cannot grant permission.</p>
        <template v-else>
          <PreparedOperationView :operation="forms[0].operation" />
          <details><summary>Review identity</summary><code>{{ forms[0].fingerprint }}</code></details>
          <div class="composer-actions">
            <button type="button" class="primary-button" :disabled="busy" @click="review(true)">Approve this operation</button>
            <button type="button" class="quiet" :disabled="busy" @click="review(false)">Reject operation</button>
          </div>
        </template>
      </template>
      <div class="composer-actions">
        <button v-if="task.interaction_origin !== 'policy_approval'" type="submit" class="primary-button" :disabled="busy || !canRespond">Continue</button>
        <button v-if="task.interaction_origin !== 'policy_approval'" type="button" class="quiet" :disabled="busy || !canRespond" @click="respond('decline')">Decline</button>
        <button type="button" class="quiet" :disabled="busy" @click="emit('cancel')">Cancel assignment</button>
      </div>
    </form>
  </section>
</template>

<style scoped>
.interaction-panel { margin-top: 20px; padding: 16px; border: 1px solid #7dd3fc; border-radius: 10px; }
fieldset { border: 0; padding: 0; margin-bottom: 12px; }
legend { font-weight: 700; }
.interaction-field { display: grid; gap: 6px; margin: 12px 0; }
.interaction-field input[type="checkbox"] { width: auto; justify-self: start; }
select { color: inherit; background: #0c1524; padding: 10px; border: 1px solid #30445f; border-radius: 8px; }
</style>
