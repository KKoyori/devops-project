{{/* Labels qui identifient les pods d'un composant. Contexte : (dict "root" $ "component" "backend") */}}
{{- define "wikimaster.selectorLabels" -}}
app.kubernetes.io/name: wikimaster
app.kubernetes.io/instance: {{ .root.Release.Name }}
app.kubernetes.io/component: {{ .component }}
{{- end }}

{{- define "wikimaster.labels" -}}
{{ include "wikimaster.selectorLabels" . }}
app.kubernetes.io/managed-by: {{ .root.Release.Service }}
{{- end }}

{{/* Réglages communs aux pods de l'application : sécurité et résilience. */}}
{{- define "wikimaster.podDefaults" -}}
automountServiceAccountToken: false
terminationGracePeriodSeconds: 30
# Si un nœud tombe, recrée les pods ailleurs après 30 s au lieu de 5 min.
tolerations:
  - key: node.kubernetes.io/unreachable
    operator: Exists
    effect: NoExecute
    tolerationSeconds: 30
  - key: node.kubernetes.io/not-ready
    operator: Exists
    effect: NoExecute
    tolerationSeconds: 30
# Répartit les pods sur des nœuds différents.
topologySpreadConstraints:
  - maxSkew: 1
    topologyKey: kubernetes.io/hostname
    whenUnsatisfiable: DoNotSchedule
    nodeTaintsPolicy: Honor
    matchLabelKeys: [pod-template-hash]
    labelSelector:
      matchLabels:
        {{- include "wikimaster.selectorLabels" . | nindent 8 }}
{{- end }}

{{- define "wikimaster.containerSecurity" -}}
allowPrivilegeEscalation: false
readOnlyRootFilesystem: true
capabilities:
  drop: [ALL]
{{- end }}
