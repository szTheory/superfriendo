# External API coverage declaration

No external API integration: Phase4's product is a local C17 runner, installed
package and consumer proof; it adds no application API/SDK/service dependency.
GitHub is bounded delivery tooling gated by actual hosting/upload/run authority,
not a product integration promising GitHub's general capability surface.

The bounded tooling actions are: inspect the exact target privately/read-only;
after G5, create/use only the named private repository and configure its remote;
upload only the reviewed source/workflow/history payload; trigger exactly one
approved canonical workflow; inspect that run's status/logs/artifacts and record
its critical path. No general issues, pull requests, projects, discussions,
organization/account administration, public publication, releases/deployment,
secrets provisioning or unrelated workflow management is requested or planned.
All other GitHub product capabilities are outside the accepted Phase4 scope.
