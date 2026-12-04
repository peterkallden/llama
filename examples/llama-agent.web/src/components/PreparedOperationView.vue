<script setup lang="ts">
// Read-only presentation. Permission and fingerprint checks stay in the host.
import { computed } from "vue";
const props = defineProps<{ operation: unknown }>();
const details = computed(() => props.operation && typeof props.operation === "object" && !Array.isArray(props.operation)
  ? props.operation as Record<string, unknown> : {});
const command = computed(() => typeof details.value.program === "string" && Array.isArray(details.value.arguments)
  ? [details.value.program, ...details.value.arguments].map((value) => JSON.stringify(value)).join(" ") : "");
</script>

<template>
  <div class="prepared-operation">
    <template v-if="typeof details.path === 'string' && typeof details.before === 'string' && typeof details.after === 'string'">
      <p><strong>File:</strong> {{ details.path }}</p>
      <div class="change-columns">
        <section><h4>Before</h4><pre>{{ details.before }}</pre></section>
        <section><h4>After</h4><pre>{{ details.after }}</pre></section>
      </div>
    </template>
    <template v-else-if="command">
      <dl>
        <dt>Target</dt><dd>{{ details.target }}</dd>
        <template v-if="details.configuration"><dt>Configuration</dt><dd>{{ details.configuration }}</dd></template>
        <template v-if="details.test_filter"><dt>Test filter</dt><dd>{{ details.test_filter }}</dd></template>
        <template v-if="details.image"><dt>Execution image</dt><dd>{{ details.image }}</dd></template>
      </dl>
      <p>Command and arguments</p><pre>{{ command }}</pre>
      <details><summary>Source snapshot</summary><p>{{ details.source_snapshot }}</p><code>{{ details.source_snapshot_sha256 }}</code></details>
    </template>
    <pre v-else>{{ JSON.stringify(details, null, 2) }}</pre>
  </div>
</template>

<style scoped>
.change-columns { display: grid; grid-template-columns: repeat(2, minmax(0, 1fr)); gap: 12px; }
pre { white-space: pre-wrap; overflow-wrap: anywhere; max-height: 320px; overflow: auto; padding: 12px; background: #0c1524; border-radius: 6px; }
h4 { margin: 8px 0; }
dl { display: grid; grid-template-columns: auto 1fr; gap: 6px 12px; } dd { margin: 0; overflow-wrap: anywhere; }
code { overflow-wrap: anywhere; }
@media (max-width: 700px) { .change-columns { grid-template-columns: 1fr; } }
</style>
