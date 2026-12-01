# EquineRI

EquineRI est une **interface de rendu pour la recherche** au-dessus de Vulkan et de
Direct3D 12, écrite en C++20, avec HLSL comme langage de shaders. Son but est d'accélérer la
recherche : envoyer du travail au GPU doit être trivial, tout en gardant environ 90 % du
contrôle qu'offre une API native ([P1](design-notes/decisions.md#p1)).
{ .chapo }

!!! info "État d'avancement"
    L'API v1 est implémentée sur Vulkan et D3D12 : GPU et devices, mémoire et buffers
    placés, textures et vues, tas de descripteurs bindless et samplers, pipelines de
    calcul, graphiques et mesh avec données racine, listes de commandes, barrières,
    sections de rendu, résolutions, effacements, copies, soumission avec points de
    timeline, exécution indirecte, swapchains, ray tracing en ligne, requêtes et
    horodatages, débogage, sections natives et import d'objets, work graphs D3D12 et
    aides optionnelles. Commencez par
    [votre premier dispatch de calcul](getting-started/first-compute.md). Chaque
    fonctionnalité reçoit sa page ici au moment où elle est implémentée : une fonctionnalité
    n'est pas terminée tant que sa page n'existe pas.

## Organisation du site

1. **[Premiers pas](getting-started/build.md)** : compiler la bibliothèque et lancer les tests.
2. **Concepts** : les principes transversaux utilisés par plusieurs fonctions, comme
   [le canal d'erreurs](concepts/error-channel.md) et [la validation](concepts/validation.md).
3. **[Référence](reference/index.md)** : les pages des fonctions et structures publiques.
4. **[Accès natif](native/index.md)** : comment atteindre les objets Vulkan ou D3D12
   derrière RI.
5. **[Aides](helpers/index.md)** : des utilitaires optionnels construits uniquement sur
   l'API publique de RI, que vous pouvez remplacer par les vôtres.
<!-- internal -->
6. **[Notes de conception](design-notes/index.md)** : le journal des décisions. Les pages
   citent les décisions par leur numéro (P60, P92…).
<!-- /internal -->

Les pages qui ne sont pas encore traduites s'affichent en anglais.

## Aussi une ressource pédagogique

La plupart des pages de référence montrent le code RI à côté d'une **version native
canonique** en Vulkan et en D3D12 : la manière de faire la même chose dans votre propre
moteur de rendu. Si vous avez appris avec EquineRI et voulez écrire votre propre petit moteur
Vulkan ou D3D12, ouvrez la page de la fonctionnalité RI que vous connaissez et changez
d'onglet.

=== "RI"

    ```cpp
    --8<-- "snippets/ri/device.cpp:create-device"
    ```

=== "Vulkan"

    ```cpp
    --8<-- "snippets/vulkan/device.cpp:create-device"
    ```

=== "D3D12"

    ```cpp
    --8<-- "snippets/d3d12/device.cpp:create-device"
    ```

Les onglets sont liés : choisissez **Vulkan** une fois et tous les groupes d'onglets du site
passent à Vulkan. Le code natif n'est pas forcément ce que RI fait en interne ; c'est la
manière directe de le faire avec l'API native seule.

## Utiliser le site

- **Thème** : l'icône soleil / lune dans l'en-tête bascule entre clair, sombre et le
  réglage de votre système.
- **Langue** : l'icône en forme de globe change de langue.
- **Version** : une fois les versions publiées, un sélecteur à côté du titre bascule entre
  `latest` (la dernière version publiée), chaque version antérieure par son numéro, et `dev`
  (la branche de développement).
- **Hors ligne** : le site généré fonctionne sans serveur. Ouvrez directement
  `docs/site/site/index.html` dans votre navigateur.
