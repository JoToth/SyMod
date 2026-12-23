# Trust domains

Signing is optional by default. A host can require a signature for a plugin
and its descendants using `TrustRequirement`. A plugin can declare its own
requirements in its authenticated manifest. The effective requirements are
the maximum of inherited, host-supplied and authenticated requirements.
A child cannot weaken the inherited descendant requirement.

Use `PluginManager::load_child` to establish a parent relationship.
Dependency edges and parent relationships are independent. Unloading a parent
detaches its children while retaining their inherited requirements.

## Admission

Configure a trusted `PluginLoadAdmission` before using the manager when
signatures are required. Without an admission provider, required trust fails
closed. The host must supply its own trust anchors and admission configuration.
An invalid present signature must be rejected by the provider.

With any admission provider configured, the manager snapshots the artifact
into a sealed Linux memfd. The Workers adapter verifies its digest and detached signature in a helper, then loads that same
snapshot. The plugin's reported identity and release must match the signed
manifest before registration. ELF constructors execute during loading, before
the metadata comparison. The signed digest authenticates the loaded bytes.

The manifest binds the plugin ID, release version, SHA-256 digest and self
and descendant trust requirements. The helper uses a host-provided DER root
and a directly verifiable DER signer certificate. See
[Workers verification](../workers-isolated-verifier.md) for deployment limits.

Configure or replace the admission provider only while no manager operations
are running. Custom providers are trusted host code and must enforce the
requested trust level. Direct `Plugin::load` bypasses manager admission.
